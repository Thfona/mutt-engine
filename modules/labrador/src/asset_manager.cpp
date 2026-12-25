#include "mutt/labrador/asset_manager.h"

#include <algorithm>
#include <chrono>
#include <format>

#include "mutt/beagle/log.h"
#include "mutt/newfoundland/thread.h"

namespace mutt::labrador {

using namespace newfoundland;

AssetManager::AssetManager(FileSystem& files, AssetFolders folders, JobSystem* jobs)
    : files_(files), folders_(std::move(folders)), ownJobs_(jobs ? nullptr : std::make_unique<JobSystem>(0)),
      jobs_(jobs ? jobs : ownJobs_.get()) {}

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
    if (folders_.archive) {
        index_ = folders_.archive->index();
        return {};
    }
    if (source == IndexSource::Saved) {
        MUTT_TRY_ASSIGN(index_, AssetIndex::load(files_, folders_.project));
        return {};
    }
    MUTT_TRY_ASSIGN(ProjectListing listing, ProjectListing::read(files_, folders_.project));
    scanned_ = true;
    metaFiles_ = source == IndexSource::View     ? MetaFiles::None
                 : source == IndexSource::Inside ? MetaFiles::Inside
                                                 : MetaFiles::All;
    seen_ = listing;
    apply(std::move(listing));
    return metaFiles_ != MetaFiles::None ? index_.save(files_, folders_.project) : Result<void>();
}

std::string AssetManager::typeOf(std::string_view path) const {
    const AssetEntry* entry = index_.find(path);
    const ErasedLoader* loader = entry ? findLoader(entry->importer) : nullptr;
    return loader ? loader->typeName : std::string();
}

std::string AssetManager::settingsTypeOf(std::string_view path) const {
    const AssetEntry* entry = index_.find(path);
    const ErasedLoader* loader = entry ? findLoader(entry->importer) : nullptr;
    return loader ? loader->settingsType : std::string();
}

void AssetManager::addBuiltIn(std::string name, std::span<const std::byte> bytes) {
    builtIn_.insert_or_assign("engine://" + name, bytes);
}

Result<AssetEntry> AssetManager::resolve(const collie::AssetReference& reference, std::string_view typeName,
                                         bool quiet) const {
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
        if (entry && reference.id && !quiet) {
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
    auto entry = resolve(reference, typeName);
    if (!entry) {
        report(reference, typeName, entry.error(), requester);
        return addMissing(reference, typeName);
    }

    if (const auto it = byPath_.find(entry->path); it != byPath_.end()) {
        const std::shared_ptr<AssetSlot> slot = *slots_.get(it->second);
        if (slot->loading_) {
            report({entry->id, entry->path}, typeName, Error(ErrorCode::InvalidData, "assets depend on each other in a circle"),
                   requester);
            return nullptr;
        }
        return slot;
    }
    if (const auto it = loading_.find(entry->path); it != loading_.end()) {
        const LoadingPointer item = it->second;
        return finishLoading(*item);
    }
    return addSlot(*entry, typeName, requester, [&](AssetSlot& slot) { return loadInto(slot, *entry); });
}

void AssetManager::report(const collie::AssetReference& reference, std::string_view typeName, const Error& error,
                          std::string_view requester) {
    const std::string& path = reference.path;
    MUTT_LOG_ERROR("labrador", "could not load {}: {}{}", path.empty() ? "an asset" : path, error.text(),
                   requester.empty() ? "" : std::format(" (requested by {})", requester));
    const std::string name = path.empty() ? reference.id.toString() : path;
    failures_.insert_or_assign(std::pair(name, std::string(typeName)),
                               AssetFailure{name, std::string(typeName), error.text(), std::string(requester)});
}

std::vector<AssetFailure> AssetManager::failures() const {
    std::vector<AssetFailure> result;
    for (const auto& [key, failure] : failures_) {
        result.push_back(failure);
    }
    return result;
}

std::vector<AssetUse> AssetManager::usage() const {
    MUTT_ASSERT_MAIN_THREAD();
    std::vector<AssetUse> result;
    std::unordered_map<const AssetSlot*, std::vector<std::string>> neededBy;
    slots_.forEach([&](Handle<AssetSlot>, const std::shared_ptr<AssetSlot>& slot) {
        for (const auto& dependency : slot->dependencies_) {
            std::vector<std::string>& list = neededBy[dependency.get()];
            if (std::ranges::find(list, slot->path_) == list.end()) {
                list.push_back(slot->path_);
            }
        }
    });
    slots_.forEach([&](Handle<AssetSlot>, const std::shared_ptr<AssetSlot>& slot) {
        if (!slot->loaded_ || !slot->object_) {
            return;
        }
        const auto loader = std::ranges::find(loaders_, slot->typeName_, &ErasedLoader::typeName);
        // One of the references is the manager's own.
        result.push_back({slot.get(), slot->path_, slot->typeName_,
                          loader != loaders_.end() ? loader->memory(slot->object_.get()) : AssetMemory(),
                          static_cast<std::size_t>(slot.use_count() - 1), std::move(neededBy[slot.get()])});
    });
    std::ranges::sort(result, {}, &AssetUse::path);
    return result;
}

std::shared_ptr<AssetSlot> AssetManager::addMissing(const collie::AssetReference& reference,
                                                    std::string_view typeName) {
    for (const auto& slot : allSlots()) {
        if (!slot->found_ && slot->id_ == reference.id && slot->path_ == reference.path &&
            slot->typeName_ == typeName) {
            return slot;
        }
    }
    auto slot = std::make_shared<AssetSlot>();
    slot->id_ = reference.id;
    slot->path_ = reference.path;
    slot->typeName_ = typeName;
    usePlaceholder(*slot);
    slots_.insert(slot);
    return slot;
}

std::shared_ptr<AssetSlot> AssetManager::addSlot(const AssetEntry& entry, std::string_view typeName,
                                                 std::string_view requester,
                                                 const std::function<Result<void>(AssetSlot&)>& fill) {
    auto slot = std::make_shared<AssetSlot>();
    slot->id_ = entry.id;
    slot->path_ = entry.path;
    slot->typeName_ = typeName;
    slot->found_ = true;
    byPath_.emplace(entry.path, slots_.insert(slot));
    slot->loading_ = true;
    auto result = fill(*slot);
    slot->loading_ = false;
    if (result) {
        slot->loaded_ = true;
        failures_.erase({entry.path, slot->typeName_});
    } else {
        report({entry.id, entry.path}, typeName, result.error(), requester);
        usePlaceholder(*slot);
    }
    return slot;
}

Result<void> AssetManager::loadInto(AssetSlot& slot, const AssetEntry& entry) {
    const ErasedLoader* loader = findLoader(entry.importer);
    if (!loader || loader->typeName != slot.typeName_) {
        return Error(ErrorCode::Unsupported, "no loader reads this kind of file");
    }
    MUTT_TRY_ASSIGN(const std::vector<std::byte> bytes, readFile(entry.path));
    ReadAsset read = readAsset(*loader, entry, bytes);
    slot.sources_ = std::move(read.sources);
    return finishInto(slot, std::move(read.decoded), *this);
}

Result<void> AssetManager::finishInto(AssetSlot& slot, Result<Decoded> decoded, AssetManager& manager) {
    if (!decoded) {
        return std::move(decoded).error();
    }
    LoadContext context(manager, slot);
    MUTT_TRY_ASSIGN(slot.object_, decoded->finish(context));
    slot.contents_ = decoded->references.contentsOnly ? std::move(decoded->references.assets)
                                                      : std::vector<collie::AssetReference>();
    ++slot.version_;
    return {};
}

void AssetManager::usePlaceholder(AssetSlot& slot) const {
    const auto loader = std::ranges::find(loaders_, slot.typeName_, &ErasedLoader::typeName);
    slot.object_ = loader != loaders_.end() ? loader->placeholder() : nullptr;
    ++slot.version_;
}

std::vector<std::shared_ptr<AssetSlot>> AssetManager::allSlots() const {
    std::vector<std::shared_ptr<AssetSlot>> all;
    slots_.forEach([&](Handle<AssetSlot>, const std::shared_ptr<AssetSlot>& slot) { all.push_back(slot); });
    return all;
}

// --- Changes on disk ---

Result<void> AssetManager::reloadOne(AssetSlot& slot) {
    MUTT_TRY_ASSIGN(const AssetEntry entry, resolve({{}, slot.path_}, slot.typeName_));
    auto dependencies = std::exchange(slot.dependencies_, {});
    slot.loading_ = true;
    auto result = loadInto(slot, entry);
    slot.loading_ = false;
    if (!result) {
        slot.dependencies_ = std::move(dependencies);
        return result;
    }
    slot.loaded_ = true;
    failures_.erase({slot.path_, slot.typeName_});
    return {};
}

std::vector<std::string> AssetManager::reloadAll(std::unordered_set<AssetSlot*> wanted) {
    const auto slots = allSlots();
    const auto needs = [&](const AssetSlot& slot) {
        return std::ranges::any_of(slot.dependencies_, [&](const auto& other) { return wanted.contains(other.get()); });
    };
    for (bool grew = true; grew;) {
        grew = false;
        for (const auto& slot : slots) {
            if (slot->found_ && !wanted.contains(slot.get()) && needs(*slot)) {
                grew = wanted.insert(slot.get()).second;
            }
        }
    }
    std::vector<std::string> loaded;
    const auto load = [&](const auto& self, const std::shared_ptr<AssetSlot>& slot) -> void {
        if (!wanted.erase(slot.get())) {
            return;  // not wanted, or done
        }
        // A copy, because loading replaces the list.
        for (const auto dependencies = slot->dependencies_; const auto& dependency : dependencies) {
            self(self, dependency);
        }
        if (!slot->found_) {
            return;  // only here for what depends on it
        }
        if (const auto result = reloadOne(*slot); result) {
            loaded.push_back(slot->path_);
        } else {
            MUTT_LOG_ERROR("labrador", "could not load the new version of {}: {}.{}", slot->path_,
                           result.error().text(), slot->loaded_ ? " The old one is still used" : "");
            failures_.insert_or_assign(std::pair(slot->path_, slot->typeName_),
                                       AssetFailure{slot->path_, slot->typeName_, result.error().text(), {}});
        }
    };
    for (const auto& slot : slots) {
        load(load, slot);
    }
    std::ranges::sort(loaded);
    loaded.erase(std::ranges::unique(loaded).begin(), loaded.end());
    return loaded;
}

Result<void> AssetManager::reload(const std::string& path) {
    MUTT_ASSERT_MAIN_THREAD();
    const auto it = byPath_.find(path);
    if (it == byPath_.end()) {
        return {};
    }
    const std::shared_ptr<AssetSlot> slot = *slots_.get(it->second);
    MUTT_TRY(reloadOne(*slot));
    std::unordered_set<AssetSlot*> dependents;
    for (const auto& other : allSlots()) {
        if (other != slot && other->path_ == path && other->found_) {
            other->object_ = slot->object_;
            ++other->version_;
        }
        if (std::ranges::find(other->dependencies_, slot) != other->dependencies_.end()) {
            dependents.insert(other.get());
        }
    }
    reloadAll(std::move(dependents));
    return {};
}

FileChanges AssetManager::update() {
    MUTT_ASSERT_MAIN_THREAD();
    return scanned_ ? compare(ProjectListing::read(files_, folders_.project)) : FileChanges();
}

void AssetManager::startUpdate() {
    MUTT_ASSERT_MAIN_THREAD();
    if (scanned_ && !reading_.valid()) {
        readingIsOld_ = false;
        reading_ = std::async(std::launch::async, [&files = files_, folder = folders_.project] {
            const newfoundland::ThreadCleanup cleanup;
            return ProjectListing::read(files, folder);
        });
    }
}

std::optional<FileChanges> AssetManager::finishUpdate(bool wait) {
    MUTT_ASSERT_MAIN_THREAD();
    if (!reading_.valid() || (!wait && reading_.wait_for(std::chrono::seconds(0)) != std::future_status::ready)) {
        return std::nullopt;
    }
    auto read = reading_.get();
    return readingIsOld_ ? FileChanges() : compare(std::move(read));
}

FileChanges AssetManager::compare(Result<ProjectListing> read) {
    if (!read) {
        beagle::logger().writeRepeating("labrador.update", beagle::Severity::Error, "labrador", read.error().text());
        return {};
    }
    ProjectListing now = std::move(read).value();
    ProjectListing next = listing_;
    next.folders = now.folders;
    for (const auto& [path, stamp] : now.files) {
        const auto before = seen_.files.find(path);
        if (before != seen_.files.end() && before->second == stamp) {
            next.files.insert_or_assign(path, stamp);
        }
    }
    std::erase_if(next.files, [&](const auto& file) {
        const std::string& path = file.first;
        // A file that is missing for a moment is often being replaced.
        const bool gone = !now.files.contains(path) && !seen_.files.contains(path);
        // A new file waits for its .meta file, or it would get another one.
        const bool waits = !listing_.files.contains(path) && now.files.contains(path + ".meta") &&
                           !next.files.contains(path + ".meta");
        return gone || waits;
    });
    seen_ = std::move(now);
    return next == listing_ ? FileChanges() : takeOver(std::move(next));
}

FileChanges AssetManager::refresh() {
    MUTT_ASSERT_MAIN_THREAD();
    auto listing = ProjectListing::read(files_, folders_.project);
    if (!scanned_ || !listing) {
        MUTT_LOG_ERROR("labrador", "the project folder could not be read: {}",
                       listing ? "it uses a saved index" : listing.error().text());
        return {};
    }
    seen_ = *listing;
    return takeOver(std::move(listing).value());
}

Result<FileChanges> AssetManager::writeSettings(const std::string& path, collie::Object settings) {
    const AssetEntry* entry = index_.find(path);
    if (!entry || !entry->id) {
        return Error(ErrorCode::NotFound, "there is no asset " + path + " that can have settings");
    }
    if (metaFiles_ == MetaFiles::None) {
        return Error(ErrorCode::Unsupported, "the project was opened without writing to it");
    }
    MUTT_TRY_ASSIGN(const VirtualPath parsed, parseVirtualPath(path));
    AssetEntry changed = *entry;
    changed.settings = std::move(settings);
    MUTT_TRY(files_.writeAtomic(joinPath(folders_.project, parsed.relative) + ".meta", metaText(changed)));
    return refresh();
}

FileChanges AssetManager::apply(ProjectListing listing) {
    readingIsOld_ = true;
    const ProjectListing found = listing;
    AssetIndex next = AssetIndex::build(
        files_, folders_.project, listing, [this](std::string_view extension) { return importerFor(extension); },
        &index_, metaFiles_);
    // The .meta files that were just made are no news to the next check.
    for (const auto& file : listing.files) {
        if (!found.files.contains(file.first)) {
            seen_.files.insert(file);
        }
    }
    const AssetIndex before = std::exchange(index_, std::move(next));
    const ProjectListing filesBefore = std::exchange(listing_, std::move(listing));
    const auto stamp = [](const ProjectListing& files, std::string_view path) {
        const auto found = files.files.find(path.substr(std::string_view("res://").size()));
        return found != files.files.end() ? std::optional(found->second) : std::nullopt;
    };
    const auto isSame = [&](const AssetEntry& old, const AssetEntry& entry) {
        return old.importer == entry.importer && old.settings == entry.settings &&
               stamp(filesBefore, old.path) == stamp(listing_, entry.path);
    };

    FileChanges changes;
    std::unordered_map<std::string, std::string> moved;
    for (const auto& [path, old] : before.entries()) {
        const AssetEntry* entry = old.id ? index_.find(old.id) : nullptr;
        if (entry && entry->path != path) {
            changes.moved.emplace_back(path, entry->path);
            moved.emplace(path, entry->path);
        } else if (!index_.find(path)) {
            changes.removed.push_back(path);
        }
    }
    for (const auto& [path, entry] : index_.entries()) {
        const bool cameFromElsewhere = entry.id && before.find(entry.id);
        if (!before.find(path) && !cameFromElsewhere) {
            changes.added.push_back(path);
        }
    }

    // What was wrong with files that are gone or elsewhere now does not matter.
    std::erase_if(failures_, [&](const auto& failure) {
        const std::string& path = failure.first.first;
        return moved.contains(path) || std::ranges::binary_search(changes.removed, path);
    });
    std::unordered_set<AssetSlot*> outdated;
    byPath_.clear();
    const auto sourceChanged = [&](const std::string& path) {
        return path.starts_with("res://") && stamp(filesBefore, path) != stamp(listing_, path);
    };
    slots_.forEach([&](Handle<AssetSlot> handle, const std::shared_ptr<AssetSlot>& slot) {
        if (slot->path_.starts_with("engine://") && slot->found_) {
            byPath_.emplace(slot->path_, handle);
            return;
        }
        if (!slot->found_) {
            // A file for a reference that had none.
            const auto entry = resolve({slot->id_, slot->path_}, slot->typeName_, true);
            if (!entry) {
                return;
            }
            slot->found_ = true;
            failures_.erase({slot->path_.empty() ? slot->id_.toString() : slot->path_, slot->typeName_});
            slot->id_ = entry->id;
            slot->path_ = entry->path;
            outdated.insert(slot.get());
            byPath_.emplace(slot->path_, handle);
            return;
        }
        const AssetEntry* old = before.find(slot->path_);
        const auto target = moved.find(slot->path_);
        const AssetEntry* entry = index_.find(target != moved.end() ? target->second : slot->path_);
        if (!entry) {
            slot->found_ = false;
            slot->loaded_ = false;
            slot->dependencies_.clear();
            usePlaceholder(*slot);
            if (slot.use_count() > 1) {
                failures_.insert_or_assign(std::pair(slot->path_, slot->typeName_),
                                           AssetFailure{slot->path_, slot->typeName_, "the file was removed", {}});
            }
            outdated.insert(slot.get());
            return;
        }
        slot->path_ = entry->path;
        slot->id_ = entry->id;
        if (!old || !isSame(*old, *entry) || std::ranges::any_of(slot->sources_, sourceChanged)) {
            outdated.insert(slot.get());
        }
        byPath_.emplace(slot->path_, handle);
    });
    restartLoading(moved, isSame);
    changes.loaded = reloadAll(std::move(outdated));
    return changes;
}

FileChanges AssetManager::takeOver(ProjectListing listing) {
    FileChanges changes = apply(std::move(listing));
    if (const auto saved = metaFiles_ != MetaFiles::None ? index_.save(files_, folders_.project) : Result<void>(); !saved) {
        MUTT_LOG_ERROR("labrador", "{}", saved.error().text());
    }
    return changes;
}

Handle<AssetSlot> AssetManager::findHandle(const AssetSlot* slot) const {
    if (!slot) {
        return {};
    }
    Handle<AssetSlot> found;
    slots_.forEach([&](Handle<AssetSlot> handle, const std::shared_ptr<AssetSlot>& other) {
        found = other.get() == slot ? handle : found;
    });
    return found;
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
            const auto it = byPath_.find((*slots_.get(handle))->path());
            if (it != byPath_.end() && it->second == handle) {
                byPath_.erase(it);
            }
            slots_.erase(handle);
            changed = true;
        }
    }
    for (const ErasedLoader& loader : loaders_) {
        loader.collected();
    }
}

Result<std::vector<std::byte>> AssetManager::readFile(std::string_view text) const {
    MUTT_TRY_ASSIGN(const VirtualPath path, parseVirtualPath(text));
    switch (path.root) {
        case Root::Res:
            if (folders_.archive) {
                return folders_.archive->read(path.relative);
            }
            return files_.read(joinPath(folders_.project, path.relative));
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
