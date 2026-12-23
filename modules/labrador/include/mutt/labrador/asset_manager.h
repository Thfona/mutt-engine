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
#include "mutt/basenji/result.h"
#include "mutt/collie/serialize.h"
#include "mutt/collie/value.h"
#include "mutt/labrador/asset.h"
#include "mutt/labrador/asset_index.h"
#include "mutt/labrador/virtual_path.h"

// Loads, shares, and unloads assets. See docs/specs/labrador.md §3.

namespace mutt::labrador {

class AssetManager;

// Passed to AssetLoader::finalize, so that an asset can load others. They stay loaded for as long as the asset does.
class LoadContext {
public:
    LoadContext(AssetManager& manager, AssetSlot& slot) : manager_(manager), slot_(slot) {}

    template <class T>
    AssetRef<T> load(const collie::AssetReference& reference);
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

// Turns a file into an asset in two steps, so that the first can move to another thread in M2.
template <class T>
class AssetLoader {
public:
    using Decoded = typename T::Decoded;

    virtual ~AssetLoader() = default;
    // Must not touch shared state.
    virtual Result<Decoded> decode(std::span<const std::byte> bytes, const collie::Value& settings) = 0;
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

enum class IndexSource {
    Scan,   // development builds: read the folder, and save the index
    Saved,  // release builds: read the saved index only
};

class AssetManager {
public:
    AssetManager(newfoundland::FileSystem& files, AssetFolders folders);
    ~AssetManager();
    AssetManager(const AssetManager&) = delete;
    AssetManager& operator=(const AssetManager&) = delete;

    // The importer is the name written in .meta files. Extensions are in lower case, with a dot.
    template <class T>
    void addLoader(std::string importer, std::vector<std::string> extensions, std::unique_ptr<AssetLoader<T>> loader) {
        addErasedLoader({std::move(importer), T::assetTypeName, std::move(extensions), eraseDecode<T>(loader.get()),
                         [raw = loader.get()] { return std::static_pointer_cast<void>(raw->placeholder()); },
                         [raw = loader.get()] { raw->collected(); },
                         std::shared_ptr<void>(std::move(loader))});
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

    // Direct access to files, for code that does not need an asset. res:// is read-only here.
    Result<std::vector<std::byte>> readFile(std::string_view path) const;
    Result<std::string> readText(std::string_view path) const;
    Result<void> writeUserFile(std::string_view path, std::string_view text) const;
    const AssetFolders& folders() const { return folders_; }
    newfoundland::FileSystem& files() const { return files_; }

private:
    using Finish = std::function<Result<std::shared_ptr<void>>(LoadContext&)>;
    using Decode = std::function<Result<Finish>(std::span<const std::byte>, const collie::Value&)>;
    struct ErasedLoader {
        std::string importer;
        std::string typeName;
        std::vector<std::string> extensions;
        Decode decode;
        std::function<std::shared_ptr<void>()> placeholder;
        std::function<void()> collected;
        std::shared_ptr<void> owner;
        std::string settingsType{};
    };

    template <class T>
    static Decode eraseDecode(AssetLoader<T>* loader) {
        return [loader](std::span<const std::byte> bytes, const collie::Value& settings) -> Result<Finish> {
            MUTT_TRY_ASSIGN(auto decoded, loader->decode(bytes, settings));
            auto shared = std::make_shared<typename T::Decoded>(std::move(decoded));
            return Finish([loader, shared](LoadContext& context) -> Result<std::shared_ptr<void>> {
                MUTT_TRY_ASSIGN(auto asset, loader->finalize(std::move(*shared), context));
                return std::shared_ptr<void>(std::move(asset));
            });
        };
    }

    void addErasedLoader(ErasedLoader loader);
    const ErasedLoader* findLoader(std::string_view importer) const;
    std::string importerFor(std::string_view extension) const;
    Handle<AssetSlot> findHandle(const AssetSlot* slot) const;
    Result<void> loadInto(AssetSlot& slot, const AssetEntry& entry);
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

    bool scanned_ = false;
    ProjectListing listing_;  // that the index was made from
    ProjectListing seen_;     // in the last check
    std::future<Result<ProjectListing>> reading_;
    bool readingIsOld_ = false;  // the index was made again in the meantime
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
