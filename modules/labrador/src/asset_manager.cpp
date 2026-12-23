#include "mutt/labrador/asset_manager.h"

#include <algorithm>
#include <format>

#include "mutt/beagle/log.h"

namespace mutt::labrador {

using namespace newfoundland;

AssetManager::AssetManager(FileSystem& files, AssetFolders folders) : files_(files), folders_(std::move(folders)) {}

AssetManager::~AssetManager() {
    collect();
}

void AssetManager::addErasedLoader(ErasedLoader loader) {
    if (findLoader(loader.importer)) {
        problems_.push_back(std::format("two loaders are called \"{}\"", loader.importer));
    }
    for (const std::string& extension : loader.extensions) {
        if (const std::string other = importerFor(extension); !other.empty()) {
            problems_.push_back(std::format("the loaders \"{}\" and \"{}\" both read {} files", other, loader.importer,
                                            extension));
        }
    }
    loaders_.push_back(std::move(loader));
}

Result<void> AssetManager::checkLoaders() const {
    if (problems_.empty()) {
        return {};
    }
    std::string text = "asset loaders conflict";
    for (const std::string& problem : problems_) {
        text += "\n  " + problem;
    }
    return Error(ErrorCode::InvalidArgument, text);
}

std::vector<const AssetEntry*> AssetManager::entriesOfType(std::string_view typeName) const {
    std::vector<const AssetEntry*> result;
    for (const auto& [path, entry] : index_.entries()) {
        const ErasedLoader* loader = findLoader(entry.importer);
        if (loader && loader->typeName == typeName) {
            result.push_back(&entry);
        }
    }
    return result;
}

const AssetManager::ErasedLoader* AssetManager::findLoader(std::string_view importer) const {
    const auto it = std::ranges::find(loaders_, importer, &ErasedLoader::importer);
    return it != loaders_.end() ? &*it : nullptr;
}

std::string AssetManager::importerFor(std::string_view extension) const {
    for (const ErasedLoader& loader : loaders_) {
        if (std::ranges::find(loader.extensions, extension) != loader.extensions.end()) {
            return loader.importer;
        }
    }
    return {};
}

bool AssetManager::hasType(std::string_view typeName) const {
    return std::ranges::find(loaders_, typeName, &ErasedLoader::typeName) != loaders_.end();
}

Result<void> AssetManager::openIndex(IndexSource source) {
    if (source == IndexSource::Saved) {
        MUTT_TRY_ASSIGN(index_, AssetIndex::load(files_, folders_.project));
        return {};
    }
    MUTT_TRY_ASSIGN(index_, AssetIndex::scan(files_, folders_.project,
                                             [this](std::string_view extension) { return importerFor(extension); }));
    return index_.save(files_, folders_.project);
}

void AssetManager::addBuiltIn(std::string name, std::span<const std::byte> bytes) {
    builtIn_.insert_or_assign("engine://" + name, bytes);
}

Result<AssetEntry> AssetManager::resolve(const collie::AssetReference& reference, std::string_view typeName) const {
    const AssetEntry* entry = reference.id ? index_.find(reference.id) : nullptr;
    if (!entry && reference.path.empty()) {
        return Error(ErrorCode::NotFound, std::format("no asset has the ID {}", reference.id.toString()));
    }
    if (!entry) {
        MUTT_TRY_ASSIGN(const VirtualPath path, parseVirtualPath(reference.path));
        if (path.root == Root::Engine) {
            if (!builtIn_.contains(reference.path)) {
                return Error(ErrorCode::NotFound, "the engine has no such file");
            }
            return AssetEntry{{}, reference.path, importerFor(extensionOf(reference.path)), {}};
        }
        entry = index_.find(reference.path);
        if (entry && reference.id) {
            MUTT_LOG_WARN("labrador", "no asset has the ID {}, so {} is used by its path", reference.id.toString(),
                          reference.path);
        }
    }
    if (!entry) {
        if (const AssetEntry* similar = index_.findIgnoringCase(reference.path)) {
            return Error(ErrorCode::NotFound,
                         std::format("upper and lower case do not match. The file is called {}", similar->path));
        }
        return Error(ErrorCode::NotFound, "file not found");
    }
    const ErasedLoader* loader = findLoader(entry->importer);
    if (!loader) {
        return Error(ErrorCode::Unsupported, std::format("there is no importer called \"{}\"", entry->importer));
    }
    if (loader->typeName != typeName) {
        return Error(ErrorCode::InvalidArgument,
                     std::format("it is an asset of type {}, but the type {} is needed", loader->typeName, typeName));
    }
    return *entry;
}

std::shared_ptr<AssetSlot> AssetManager::loadUntyped(const collie::AssetReference& reference, std::string_view typeName,
                                                     std::string_view requester) {
    MUTT_ASSERT_MAIN_THREAD();
    const auto report = [&](const std::string& path, const Error& error) {
        MUTT_LOG_ERROR("labrador", "could not load {}: {}{}", path, error.text(),
                       requester.empty() ? "" : std::format(" (requested by {})", requester));
    };
    const auto usePlaceholder = [&](AssetSlot& slot) {
        for (const ErasedLoader& loader : loaders_) {
            if (loader.typeName == typeName) {
                slot.object_ = loader.placeholder();
            }
        }
    };

    auto entry = resolve(reference, typeName);
    if (!entry) {
        auto slot = std::make_shared<AssetSlot>();
        slot->id_ = reference.id;
        slot->path_ = reference.path;
        slot->typeName_ = typeName;
        report(reference.path.empty() ? "an asset" : reference.path, entry.error());
        usePlaceholder(*slot);
        // It is not shared, so that a later request finds the file if it has appeared.
        return slot;
    }

    if (const auto it = byPath_.find(entry->path); it != byPath_.end()) {
        const std::shared_ptr<AssetSlot> slot = *slots_.get(it->second);
        if (slot->loading_) {
            report(entry->path, Error(ErrorCode::InvalidData, "assets depend on each other in a circle"));
            return nullptr;
        }
        return slot;
    }

    auto slot = std::make_shared<AssetSlot>();
    slot->id_ = entry->id;
    slot->path_ = entry->path;
    slot->typeName_ = typeName;
    byPath_.emplace(entry->path, slots_.insert(slot));
    const auto stamp = stampOf(entry->path);
    watches_[entry->path] = {stamp, stamp};
    slot->loading_ = true;
    auto result = loadInto(*slot, *entry);
    slot->loading_ = false;
    if (result) {
        slot->loaded_ = true;
    } else {
        report(entry->path, result.error());
        usePlaceholder(*slot);
    }
    return slot;
}

Result<void> AssetManager::loadInto(AssetSlot& slot, const AssetEntry& entry) {
    const ErasedLoader* loader = findLoader(entry.importer);
    if (!loader) {
        return Error(ErrorCode::Unsupported, "no loader reads this kind of file");
    }
    MUTT_TRY_ASSIGN(const std::vector<std::byte> bytes, readFile(entry.path));
    MUTT_TRY_ASSIGN(const Finish finish, loader->decode(bytes, entry.settings));
    LoadContext context(*this, slot);
    MUTT_TRY_ASSIGN(slot.object_, finish(context));
    return {};
}

std::optional<FileStamp> AssetManager::stampOf(const std::string& path) const {
    const auto parsed = parseVirtualPath(path);
    return parsed && parsed->root == Root::Res ? files_.stamp(joinPath(folders_.project, parsed->relative)) : std::nullopt;
}

Result<void> AssetManager::reload(const std::string& path) {
    MUTT_ASSERT_MAIN_THREAD();
    const auto it = byPath_.find(path);
    if (it == byPath_.end()) {
        return {};
    }
    // The stamp is taken first, so that a change during the load is found by the next check.
    const auto stamp = stampOf(path);
    watches_[path] = {stamp, stamp};
    const std::shared_ptr<AssetSlot> slot = *slots_.get(it->second);
    MUTT_TRY_ASSIGN(const AssetEntry entry, resolve({{}, path}, slot->typeName_));
    auto dependencies = std::exchange(slot->dependencies_, {});
    slot->loading_ = true;
    auto result = loadInto(*slot, entry);
    slot->loading_ = false;
    if (!result) {
        slot->dependencies_ = std::move(dependencies);
        return result;
    }
    slot->loaded_ = true;
    return {};
}

std::vector<std::string> AssetManager::reloadChanged(std::string_view typeName) {
    std::vector<std::string> ready;
    slots_.forEach([&](Handle<AssetSlot>, const std::shared_ptr<AssetSlot>& slot) {
        if (slot->typeName() != typeName) {
            return;
        }
        Watch& watch = watches_[slot->path()];
        const auto now = stampOf(slot->path());
        // A file that is missing for a moment is often being replaced.
        if (now && now != watch.read && now == watch.seen) {
            ready.push_back(slot->path());
        }
        watch.seen = now;
    });
    std::ranges::sort(ready);
    std::erase_if(ready, [&](const std::string& path) {
        const auto result = reload(path);
        if (!result) {
            MUTT_LOG_ERROR("labrador", "could not load the new version of {}: {}. The old one is still used", path,
                           result.error().text());
        }
        return !result;
    });
    return ready;
}

Handle<AssetSlot> AssetManager::findHandle(const AssetSlot* slot) const {
    if (!slot) {
        return {};
    }
    const auto it = byPath_.find(slot->path());
    return it != byPath_.end() && slots_.get(it->second)->get() == slot ? it->second : Handle<AssetSlot>{};
}

void AssetManager::collect() {
    // Unloading an asset can release the last reference to another.
    for (bool changed = true; changed;) {
        changed = false;
        std::vector<Handle<AssetSlot>> unused;
        slots_.forEach([&](Handle<AssetSlot> handle, const std::shared_ptr<AssetSlot>& slot) {
            if (slot.use_count() == 1) {
                unused.push_back(handle);
            }
        });
        for (const Handle<AssetSlot> handle : unused) {
            byPath_.erase((*slots_.get(handle))->path());
            watches_.erase((*slots_.get(handle))->path());
            slots_.erase(handle);
            changed = true;
        }
    }
}

Result<std::vector<std::byte>> AssetManager::readFile(std::string_view text) const {
    MUTT_TRY_ASSIGN(const VirtualPath path, parseVirtualPath(text));
    switch (path.root) {
        case Root::Res: return files_.read(joinPath(folders_.project, path.relative));
        case Root::User: return files_.read(joinPath(folders_.user, path.relative));
        case Root::Engine: break;
    }
    const auto it = builtIn_.find(text);
    if (it == builtIn_.end()) {
        return Error(ErrorCode::NotFound, "the engine has no such file");
    }
    return std::vector<std::byte>(it->second.begin(), it->second.end());
}

Result<std::string> AssetManager::readText(std::string_view path) const {
    MUTT_TRY_ASSIGN(const std::vector<std::byte> bytes, readFile(path));
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

Result<void> AssetManager::writeUserFile(std::string_view text, std::string_view content) const {
    MUTT_TRY_ASSIGN(const VirtualPath path, parseVirtualPath(text));
    if (path.root != Root::User) {
        return Error(ErrorCode::InvalidArgument, std::format("{} is read-only. Games write to user://", text));
    }
    const std::string file = joinPath(folders_.user, path.relative);
    MUTT_TRY(files_.createFolder(file.substr(0, file.rfind('/'))));
    return files_.writeAtomic(file, content);
}

}  // namespace mutt::labrador
