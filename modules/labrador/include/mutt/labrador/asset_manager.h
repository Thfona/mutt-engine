#pragma once

#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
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
};

struct AssetFolders {
    std::string project;  // res://
    std::string user;     // user://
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
                         std::shared_ptr<void>(std::move(loader))});
    }
    // Reports problems with the loaders themselves, such as two for one extension.
    Result<void> checkLoaders() const;

    // Whether there is a loader for a type, such as "Texture".
    bool hasType(std::string_view typeName) const;

    Result<void> openIndex(IndexSource source);
    const AssetIndex& index() const { return index_; }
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

    // Reads a loaded asset again. Existing references see the new version. If it does not load, the old one stays.
    // Nothing happens if it is not loaded.
    Result<void> reload(const std::string& path);
    // Finds loaded project files of a type that were changed since they were read, and reloads them. A file counts once
    // two calls in a row find it unchanged, so that a half-written one is not read. Problems are logged. Returns the
    // paths of those that loaded. Called about once a second. See docs/specs/labrador.md §4.1.
    std::vector<std::string> reloadChanged(std::string_view typeName);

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
        std::shared_ptr<void> owner;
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
    std::optional<newfoundland::FileStamp> stampOf(const std::string& path) const;
    Result<void> loadInto(AssetSlot& slot, const AssetEntry& entry);
    // Finds the entry for a reference, or explains why there is none.
    Result<AssetEntry> resolve(const collie::AssetReference& reference, std::string_view typeName) const;

    newfoundland::FileSystem& files_;
    AssetFolders folders_;
    std::vector<ErasedLoader> loaders_;
    std::vector<std::string> problems_;
    AssetIndex index_;
    std::map<std::string, std::span<const std::byte>, std::less<>> builtIn_;
    SlotMap<std::shared_ptr<AssetSlot>, AssetSlot> slots_;
    std::unordered_map<std::string, Handle<AssetSlot>> byPath_;

    struct Watch {
        std::optional<newfoundland::FileStamp> read;  // when it was loaded
        std::optional<newfoundland::FileStamp> seen;  // in the last check
    };
    std::unordered_map<std::string, Watch> watches_;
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
