#pragma once

#include <cstddef>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "mutt/basenji/handle.h"
#include "mutt/basenji/jobs.h"
#include "mutt/basenji/result.h"
#include "mutt/collie/serialize.h"
#include "mutt/collie/value.h"
#include "mutt/labrador/archive.h"
#include "mutt/labrador/asset.h"
#include "mutt/labrador/asset_index.h"
#include "mutt/labrador/asset_load.h"
#include "mutt/labrador/import.h"
#include "mutt/labrador/virtual_path.h"

// Loads, shares, and unloads assets. See docs/specs/labrador.md §3.

namespace mutt::labrador {

class AssetManager;

// A loaded asset. See AssetManager::usage.
struct AssetUse {
    const AssetSlot* slot = nullptr;  // only to compare
    std::string path;
    std::string type;
    AssetMemory memory;
    std::size_t references = 0;
    std::vector<std::string> neededBy;  // paths of other assets
};

// An asset that could not be loaded.
struct AssetFailure {
    std::string path;  // or its ID, if that is all that is known
    std::string type;
    std::string reason;
    std::string requester;  // may be empty
};

// Passed to AssetLoader::finalize, so that an asset can load others. They stay loaded for as long as the asset does.
class LoadContext {
public:
    LoadContext(AssetManager& manager, AssetSlot& slot) : manager_(manager), slot_(slot) {}

    template <class T>
    AssetRef<T> load(const collie::AssetReference& reference);
    // The same, but nothing happens if the other asset is waiting for this one or needs it already. For assets that only
    // want to have others ready, such as two prefabs that create each other.
    void preload(const collie::AssetReference& reference);
    const std::string& path() const { return slot_.path(); }
    // The version that is being replaced. nullptr if the asset is loaded for the first time.
    template <class T>
    const T* previous() const {
        return slot_.isLoaded() ? static_cast<const T*>(slot_.object_.get()) : nullptr;
    }

private:
    friend class AssetManager;
    AssetManager& manager_;
    AssetSlot& slot_;
};

// The other assets that a file mentions.
struct AssetReferences {
    std::vector<collie::AssetReference> assets{};
    // finalize does not load them. They are then loaded in the background only if this asset itself was asked for, so
    // that a door to the next level does not load everything in it.
    bool contentsOnly = false;
};

// What may be sent to the GPU in one frame.
struct UploadBudget {
    std::size_t total = 0;
    std::size_t left = 0;
};

// Turns a file into an asset in two steps. The first runs on another thread when an asset is loaded in the background.
template <class T>
class AssetLoader {
public:
    using Decoded = typename T::Decoded;

    virtual ~AssetLoader() = default;

    // For a file that takes long to prepare: import turns it into something else, which decode then reads in its place.
    // The result is kept until the file, its settings, or this number changes. 0 means that decode reads the file.
    virtual int importVersion() const { return 0; }
    // Any thread. Must not touch shared state.
    virtual Result<std::vector<std::byte>> import(std::span<const std::byte>, const collie::Value&, ImportContext&) {
        return Error(ErrorCode::Unsupported, "nothing imports this kind of file");
    }
    // What an exported game for this system needs of an imported file.
    virtual Result<std::vector<std::byte>> forGames(std::vector<std::byte> imported) { return imported; }
    // False for files that only other files are made of. Games are exported without them.
    virtual bool belongsInGames() const { return true; }

    // Must not touch shared state.
    virtual Result<Decoded> decode(std::span<const std::byte> bytes, const collie::Value& settings) = 0;
    // Also without shared state. What finalize will load, so that this happens in the background too.
    virtual AssetReferences references(const Decoded&) const { return {}; }
    // Main thread, and only for assets that are loaded in the background. Called once per frame until it returns true.
    // Splits up work that would take too long for one frame. finalize must do whatever is left.
    virtual Result<bool> prepare(Decoded&, UploadBudget&) { return true; }
    // Runs on the main thread.
    virtual Result<std::unique_ptr<T>> finalize(Decoded decoded, LoadContext& context) = 0;
    // Used in place of an asset that did not load.
    virtual std::shared_ptr<T> placeholder() { return nullptr; }
    // Assets without references were just unloaded, which happens after a scene change.
    virtual void collected() {}
};

struct AssetFolders {
    std::string project;  // res://
    std::string user;     // user://
    // If there is one, res:// is in it, and the project folder is not used.
    std::shared_ptr<const Archive> archive{};
};

// What happened to the files of a project. Paths of assets, sorted.
struct FileChanges {
    // Loaded assets that have a new version, including those that depend on a changed file and those that were missing.
    std::vector<std::string> loaded;
    std::vector<std::string> added;
    std::vector<std::string> removed;
    // From and to.
    std::vector<std::pair<std::string, std::string>> moved;
    bool empty() const { return loaded.empty() && added.empty() && removed.empty() && moved.empty(); }
};

// How much of a frame loading in the background may use. See docs/specs/labrador.md §4.2.
struct LoadLimits {
    double seconds = 0.002;  // of work on the main thread. At least one asset is finished in any case
    std::size_t uploadBytes = std::size_t{8} << 20;
};

enum class IndexSource {
    Scan,    // development builds: read the folder, and save the index
    Inside,  // the same, but write nothing behind links that lead out of the project
    View,    // read the folder, and write nothing to it except what is imported
    Saved,   // release builds: read the saved index only
};

class AssetManager {
public:
    // The job system must be destroyed before the manager. Without one, everything runs on the main thread.
    AssetManager(newfoundland::FileSystem& files, AssetFolders folders, JobSystem* jobs = nullptr);
    ~AssetManager();
    AssetManager(const AssetManager&) = delete;
    AssetManager& operator=(const AssetManager&) = delete;

    // The importer is the name written in .meta files. Extensions are in lower case, with a dot.
    template <class T>
    void addLoader(std::string importer, std::vector<std::string> extensions, std::unique_ptr<AssetLoader<T>> loader) {
        AssetLoader<T>* raw = loader.get();
        ErasedImport import{raw->importVersion(),
                            [raw](std::span<const std::byte> bytes, const collie::Value& settings,
                                  ImportContext& context) { return raw->import(bytes, settings, context); },
                            [raw](std::vector<std::byte> bytes) { return raw->forGames(std::move(bytes)); }};
        addErasedLoader({std::move(importer), T::assetTypeName, std::move(extensions), eraseDecode<T>(raw),
                         [raw] { return std::static_pointer_cast<void>(raw->placeholder()); },
                         [raw] { raw->collected(); }, measure<T>, std::shared_ptr<void>(std::move(loader)),
                         std::move(import), raw->belongsInGames()});
    }
    // The same, for assets with import settings. They are described by a registered struct, such as "TextureSettings".
    template <class T>
    void addLoader(std::string importer, std::vector<std::string> extensions, std::unique_ptr<AssetLoader<T>> loader,
                   std::string settingsType) {
        addLoader<T>(std::move(importer), std::move(extensions), std::move(loader));
        loaders_.back().settingsType = std::move(settingsType);
    }
    // Whether a file with this name would become an asset.
    bool canLoad(std::string_view path) const { return !importerFor(extensionOf(path)).empty(); }
    // Reports problems with the loaders themselves, such as two for one extension.
    Result<void> checkLoaders() const;

    // Whether there is a loader for a type, such as "Texture".
    bool hasType(std::string_view typeName) const;

    Result<void> openIndex(IndexSource source);
    const AssetIndex& index() const { return index_; }
    // Everything in the project folder when it was read last. Empty with a saved index.
    const ProjectListing& listing() const { return listing_; }
    // The type of an asset in the index, such as "Texture". Empty if there is no such asset.
    std::string typeOf(std::string_view path) const;
    // The struct that describes its import settings. Empty if it has none.
    std::string settingsTypeOf(std::string_view path) const;

    // Looks for files that other programs have changed, and takes over the changes: references see new versions, follow
    // files that were moved, and show the placeholder for files that are gone. A file counts once two calls in a row find
    // it unchanged, so that a half-written one is not read. Problems are logged. Does nothing with a saved index. See
    // docs/specs/labrador.md §4.1.
    FileChanges update();
    // The same in two steps, because reading a large folder takes longer than a frame. The first reads the folder on
    // another thread, and does nothing if that is still going on. The second returns nothing until it is done, or waits.
    void startUpdate();
    std::optional<FileChanges> finishUpdate(bool wait = false);
    // The same for changes that this program has made itself, which are complete.
    FileChanges refresh();
    // Writes the import settings of an asset into its .meta file and loads it again.
    Result<FileChanges> writeSettings(const std::string& path, collie::Object settings);

    // The form in which an exported game has an asset that is imported, or nothing if the game has the file itself.
    // This can take a while.
    Result<std::optional<std::vector<std::byte>>> importForGame(const std::string& path) const;
    // Whether exported games contain an asset.
    bool belongsInGames(std::string_view path) const;

    // Every asset of a type, such as "Texture", sorted by path.
    std::vector<const AssetEntry*> entriesOfType(std::string_view typeName) const;

    // Adds a file to engine://. The bytes must live as long as the manager.
    void addBuiltIn(std::string name, std::span<const std::byte> bytes);

    // Never fails: a problem is logged with the requester, and the reference is empty or holds a placeholder.
    // The reference keeps its path and ID in either case, so saving a scene does not lose them.
    template <class T>
    AssetRef<T> load(std::string_view path, std::string_view requester = {}) {
        return AssetRef<T>(loadUntyped({{}, std::string(path)}, T::assetTypeName, requester));
    }
    template <class T>
    AssetRef<T> load(const collie::AssetReference& reference, std::string_view requester = {}) {
        return AssetRef<T>(loadUntyped(reference, T::assetTypeName, requester));
    }
    std::shared_ptr<AssetSlot> loadUntyped(const collie::AssetReference& reference, std::string_view typeName,
                                           std::string_view requester);

    // --- In the background ---

    // Loads assets of any type while the game keeps running. Problems are logged, and listed in the result, which keeps
    // the assets loaded.
    std::shared_ptr<AssetLoad> loadAsync(std::span<const std::string> paths);
    // Hands out the results of all jobs, and finishes assets within the limits. Called at the start of each frame.
    void updateLoading(const LoadLimits& limits = {});
    JobSystem& jobs() { return *jobs_; }

    template <class T>
    AssetHandle<T> handle(const AssetRef<T>& reference) const {
        return {findHandle(reference.slot().get())};
    }
    template <class T>
    const T* get(AssetHandle<T> handle) const {
        const auto* slot = slots_.get(handle.slot);
        return slot ? AssetRef<T>(*slot).get() : nullptr;
    }

    // Reads a loaded asset again, and those that depend on it. Existing references see the new version. If it does not
    // load, the old one stays. Nothing happens if it is not loaded.
    Result<void> reload(const std::string& path);

    // Unloads every asset without references. Called at the end of a scene change.
    void collect();
    std::size_t loadedCount() const { return slots_.size(); }

    // Every loaded asset, sorted by path.
    std::vector<AssetUse> usage() const;
    // Assets that did not load, or whose newest version did not, until they do. Sorted by path. Also those that are not
    // needed anymore.
    std::vector<AssetFailure> failures() const;

    // Direct access to files, for code that does not need an asset. res:// is read-only here.
    Result<std::vector<std::byte>> readFile(std::string_view path) const;
    Result<std::string> readText(std::string_view path) const;
    Result<void> writeUserFile(std::string_view path, std::string_view text) const;
    const AssetFolders& folders() const { return folders_; }
    newfoundland::FileSystem& files() const { return files_; }

private:
    using Finish = std::function<Result<std::shared_ptr<void>>(LoadContext&)>;
    struct Decoded {
        std::function<Result<bool>(UploadBudget&)> prepare;
        Finish finish;
        AssetReferences references;
    };
    using Decode = std::function<Result<Decoded>(std::span<const std::byte>, const collie::Value&)>;
    struct ErasedImport {
        int version = 0;
        std::function<Result<std::vector<std::byte>>(std::span<const std::byte>, const collie::Value&, ImportContext&)>
            import;
        std::function<Result<std::vector<std::byte>>(std::vector<std::byte>)> forGames;
    };
    // What came of a file.
    struct ReadAsset {
        Result<Decoded> decoded;
        std::vector<std::string> sources{};  // other files that it was imported from, also if that failed
    };
    struct ErasedLoader {
        std::string importer;
        std::string typeName;
        std::vector<std::string> extensions;
        Decode decode;
        std::function<std::shared_ptr<void>()> placeholder;
        std::function<void()> collected;
        AssetMemory (*memory)(const void*);
        std::shared_ptr<void> owner;
        ErasedImport import;
        bool belongsInGames = true;
        std::string settingsType{};
    };

    template <class T>
    static Decode eraseDecode(AssetLoader<T>* loader) {
        return [loader](std::span<const std::byte> bytes, const collie::Value& settings) -> Result<Decoded> {
            MUTT_TRY_ASSIGN(auto data, loader->decode(bytes, settings));
            Decoded result;
            result.references = loader->references(data);
            auto shared = std::make_shared<typename T::Decoded>(std::move(data));
            result.prepare = [loader, shared](UploadBudget& budget) { return loader->prepare(*shared, budget); };
            result.finish = [loader, shared](LoadContext& context) -> Result<std::shared_ptr<void>> {
                MUTT_TRY_ASSIGN(auto asset, loader->finalize(std::move(*shared), context));
                return std::shared_ptr<void>(std::move(asset));
            };
            return result;
        };
    }

    template <class T>
    static AssetMemory measure([[maybe_unused]] const void* asset) {
        if constexpr (requires(const T& t) { t.memoryUse(); }) {
            return static_cast<const T*>(asset)->memoryUse();
        } else {
            return {};
        }
    }

    void addErasedLoader(ErasedLoader loader);
    const ErasedLoader* findLoader(std::string_view importer) const;
    std::string importerFor(std::string_view extension) const;
    Handle<AssetSlot> findHandle(const AssetSlot* slot) const;
    Result<void> loadInto(AssetSlot& slot, const AssetEntry& entry);
    static Result<void> finishInto(AssetSlot& slot, Result<Decoded> decoded, AssetManager& manager);
    // The next three can run on any thread, because they change nothing but the cache.
    ReadAsset readAsset(const ErasedLoader& loader, const AssetEntry& entry, std::span<const std::byte> bytes) const;
    // The result of the import step, from the cache if possible. Names the other files that it was made of.
    Result<std::vector<std::byte>> importAsset(const ErasedLoader& loader, const AssetEntry& entry,
                                               std::span<const std::byte> bytes,
                                               std::vector<std::string>& sources) const;
    bool isCurrent(const std::map<std::string, std::string>& hashes) const;
    // A new slot for an asset that has a file. The function fills it.
    std::shared_ptr<AssetSlot> addSlot(const AssetEntry& entry, std::string_view typeName, std::string_view requester,
                                       const std::function<Result<void>(AssetSlot&)>& fill);
    std::shared_ptr<AssetSlot> addMissing(const collie::AssetReference& reference, std::string_view typeName);
    // Logs a failure and remembers it.
    void report(const collie::AssetReference& reference, std::string_view typeName, const Error& error,
                std::string_view requester);

    // Background loading, in asset_loading.cpp.
    friend class LoadContext;
    friend class AssetLoad;
    struct Loading;
    using LoadingPointer = std::shared_ptr<Loading>;
    LoadingPointer startLoading(const collie::AssetReference& reference, std::string_view requester);
    void startReading(Loading& item);
    void addTo(AssetLoad& load, const LoadingPointer& item);
    void follow(const LoadingPointer& item, bool contents);
    void advance(const LoadingPointer& item);
    // Does whatever is left at once.
    std::shared_ptr<AssetSlot> finishLoading(Loading& item);
    void finishSome(const LoadLimits& limits);
    void forgetUnwanted();
    // The files of the project have changed. The function says whether an entry is as it was.
    void restartLoading(const std::unordered_map<std::string, std::string>& moved,
                        const std::function<bool(const AssetEntry&, const AssetEntry&)>& isSame);
    // The placeholder of its type, or nothing.
    void usePlaceholder(AssetSlot& slot) const;
    FileChanges compare(Result<ProjectListing> read);
    FileChanges apply(ProjectListing listing);
    FileChanges takeOver(ProjectListing listing);  // also saves the index
    // Loads these again, and everything that depends on them, in order of their dependencies. Returns the paths of those
    // that loaded, and logs the others.
    std::vector<std::string> reloadAll(std::unordered_set<AssetSlot*> slots);
    Result<void> reloadOne(AssetSlot& slot);
    std::vector<std::shared_ptr<AssetSlot>> allSlots() const;
    // Finds the entry for a reference, or explains why there is none. Without a warning if the path is used in place of
    // an unknown ID.
    Result<AssetEntry> resolve(const collie::AssetReference& reference, std::string_view typeName,
                               bool quiet = false) const;

    newfoundland::FileSystem& files_;
    AssetFolders folders_;
    std::vector<ErasedLoader> loaders_;
    std::vector<std::string> problems_;
    AssetIndex index_;
    std::map<std::string, std::span<const std::byte>, std::less<>> builtIn_;
    // References without a file have a slot as well. If the file appears after its asset was already loaded for others,
    // two slots share one asset.
    SlotMap<std::shared_ptr<AssetSlot>, AssetSlot> slots_;
    std::unordered_map<std::string, Handle<AssetSlot>> byPath_;  // for those with a file
    std::map<std::pair<std::string, std::string>, AssetFailure> failures_;  // by path and type

    std::unique_ptr<JobSystem> ownJobs_;
    JobSystem* jobs_;
    std::unordered_map<std::string, LoadingPointer> loading_;  // by path
    std::vector<LoadingPointer> loadingOrder_;
    std::vector<std::shared_ptr<AssetLoad>> loads_;  // that are not ready

    bool scanned_ = false;
    MetaFiles metaFiles_ = MetaFiles::All;  // with None, the index is not saved either
    ProjectListing listing_;  // that the index was made from
    ProjectListing seen_;     // in the last check
    std::future<Result<ProjectListing>> reading_;
    bool readingIsOld_ = false;  // the index was made again in the meantime
};

// Loads the assets that settings refer to. Settings cannot refer to objects.
class SettingsReader final : public collie::ReferenceReader {
public:
    SettingsReader(AssetManager& assets, std::string requester) : assets_(assets), requester_(std::move(requester)) {}
    Result<collie::Var> object(const collie::FileReference&) override { return refuse(); }
    Result<collie::Var> component(const collie::FileReference&) override { return refuse(); }
    Result<collie::Var> asset(const collie::AssetReference& reference, const std::string& assetType) override {
        return collie::Var(collie::AssetPointer(assets_.loadUntyped(reference, assetType, requester_)));
    }

private:
    static Error refuse() { return Error(ErrorCode::InvalidData, "settings cannot refer to objects"); }

    AssetManager& assets_;
    std::string requester_;
};

template <class T>
AssetRef<T> LoadContext::load(const collie::AssetReference& reference) {
    AssetRef<T> asset = manager_.load<T>(reference, slot_.path());
    if (asset.slot()) {
        slot_.dependencies_.push_back(asset.slot());
    }
    return asset;
}

}  // namespace mutt::labrador
