#include <algorithm>
#include <chrono>
#include <format>

#include "mutt/beagle/log.h"
#include "mutt/labrador/asset_manager.h"
#include "mutt/newfoundland/thread.h"

// Loading in the background. See docs/specs/labrador.md §4.2.

namespace mutt::labrador {

// An asset on its way. It gets a slot in the end, so that nothing else sees it earlier.
struct AssetManager::Loading {
    enum class Stage { Reading, Decoding, Finishing, Done };

    AssetEntry entry;
    std::string typeName;
    std::string requester;
    std::uint64_t bytes = 0;
    Stage stage = Stage::Reading;
    Job<std::vector<std::byte>> read;
    Job<ReadAsset> decode;
    std::optional<Result<Decoded>> decoded;
    std::vector<std::string> sources;
    std::vector<LoadingPointer> needs;  // that finalize asks for
    bool contentsWanted = false;        // something asked for the asset itself
    bool contentsFollowed = false;
    std::shared_ptr<AssetSlot> slot;
    std::string error;

    bool isDone() const { return stage == Stage::Done; }
    void take(Result<ReadAsset> result) {
        if (result) {
            sources = std::move(result->sources);
            decoded.emplace(std::move(result->decoded));
        } else {
            decoded.emplace(std::move(result).error());
        }
    }
    void cancel() {
        read.cancel();
        decode.cancel();
        // Assets can wait for each other in a circle.
        needs.clear();
    }
};

struct AssetLoad::Items {
    std::vector<std::shared_ptr<AssetManager::Loading>> list;
    std::unordered_set<const void*> known;
};

AssetLoad::AssetLoad() : items_(std::make_unique<Items>()) {}
AssetLoad::~AssetLoad() = default;

void AssetLoad::cancel() {
    if (!ready_) {
        cancelled_ = true;
    }
}

AssetManager::~AssetManager() {
    for (const LoadingPointer& item : loadingOrder_) {
        item->cancel();
    }
    loads_.clear();
    loadingOrder_.clear();
    loading_.clear();
    collect();
}

std::shared_ptr<AssetLoad> AssetManager::loadAsync(std::span<const std::string> paths) {
    MUTT_ASSERT_MAIN_THREAD();
    auto load = std::make_shared<AssetLoad>();
    for (const std::string& path : paths) {
        const LoadingPointer item = startLoading({{}, path}, "a load in the background");
        addTo(*load, item);
        item->contentsWanted = true;
    }
    loads_.push_back(load);
    for (std::size_t i = 0; i < load->items_->list.size(); ++i) {
        const LoadingPointer item = load->items_->list[i];
        // Those that something else has asked for before may be further along.
        if (item->stage == Loading::Stage::Finishing || item->isDone()) {
            follow(item, item->contentsWanted);
        }
    }
    return load;
}

// Always returns something, which is done at once if there is nothing to load.
AssetManager::LoadingPointer AssetManager::startLoading(const collie::AssetReference& reference,
                                                        std::string_view requester) {
    auto item = std::make_shared<Loading>();
    const AssetEntry* found = reference.id ? index_.find(reference.id) : nullptr;
    const std::string path = found ? found->path : reference.path;
    if (const auto it = loading_.find(path); it != loading_.end()) {
        return it->second;
    }
    if (const auto it = byPath_.find(path); it != byPath_.end()) {
        item->slot = *slots_.get(it->second);
        item->stage = Loading::Stage::Done;
        return item;
    }
    // Any type will do, so it is looked up first.
    const std::string typeName =
        path.starts_with("engine://") ? [&]() -> std::string {
            const ErasedLoader* loader = findLoader(importerFor(extensionOf(path)));
            return loader ? loader->typeName : std::string();
        }() : typeOf(path);
    auto entry = resolve(reference, typeName);
    if (!entry) {
        report(reference, typeName, entry.error(), requester);
        item->error = std::format("could not load {}: {}", path.empty() ? "an asset" : path, entry.error().text());
        item->stage = Loading::Stage::Done;
        return item;
    }
    item->entry = std::move(entry).value();
    item->typeName = typeName;
    item->requester = requester;
    startReading(*item);
    loading_.emplace(item->entry.path, item);
    loadingOrder_.push_back(item);
    return item;
}

void AssetManager::startReading(Loading& item) {
    const std::string& path = item.entry.path;
    if (const auto it = builtIn_.find(path); it != builtIn_.end()) {
        item.bytes = it->second.size();
    } else if (const auto parsed = parseVirtualPath(path); parsed) {
        if (folders_.archive) {
            const auto size = folders_.archive->sizeOf(parsed->relative);
            item.bytes = size ? static_cast<std::size_t>(*size) : 0;
        } else {
            const auto stamp = files_.stamp(newfoundland::joinPath(folders_.project, parsed->relative));
            item.bytes = stamp ? stamp->size : 0;
        }
    }
    item.stage = Loading::Stage::Reading;
    item.read = jobs_->submit(
        Priority::Normal,
        [this, path](JobContext&) {
            const newfoundland::ThreadCleanup cleanup;
            return readFile(path);
        },
        JobKind::Disk);
}

void AssetManager::addTo(AssetLoad& load, const LoadingPointer& item) {
    if (load.items_->known.insert(item.get()).second) {
        load.items_->list.push_back(item);
    }
}

// Starts what an asset refers to.
void AssetManager::follow(const LoadingPointer& item, bool contents) {
    std::vector<collie::AssetReference> references;
    bool contentsOnly = false;
    if (item->isDone()) {
        if (item->slot) {
            references = item->slot->contents_;
        }
        contentsOnly = true;
    } else if (item->decoded && *item->decoded) {
        const AssetReferences& found = (*item->decoded)->references;
        references = found.assets;
        contentsOnly = found.contentsOnly;
    }
    if (contentsOnly && !contents) {
        return;
    }
    item->contentsFollowed = true;
    for (const collie::AssetReference& reference : references) {
        const std::string requester = item->slot ? item->slot->path() : item->entry.path;
        const LoadingPointer other = startLoading(reference, requester);
        for (const auto& load : loads_) {
            if (load->items_->known.contains(item.get())) {
                addTo(*load, other);
            }
        }
        if (!contentsOnly && !other->isDone() && other != item) {
            item->needs.push_back(other);
        }
    }
}

void AssetManager::advance(const LoadingPointer& item) {
    if (item->stage == Loading::Stage::Reading && item->read.isDone()) {
        auto bytes = item->read.wait();
        const ErasedLoader* loader = findLoader(item->entry.importer);
        if (!bytes || !loader) {
            item->decoded.emplace(bytes ? Error(ErrorCode::Unsupported, "no loader reads this kind of file")
                                        : std::move(bytes).error());
            item->stage = Loading::Stage::Finishing;
            return;
        }
        item->stage = Loading::Stage::Decoding;
        item->decode = jobs_->submit(
            Priority::Normal,
            [this, loader, entry = item->entry, data = std::move(bytes).value()](JobContext&) {
                // Importing uses files as well.
                const newfoundland::ThreadCleanup cleanup;
                return Result<ReadAsset>(readAsset(*loader, entry, data));
            });
    }
    if (item->stage == Loading::Stage::Decoding && item->decode.isDone()) {
        item->take(item->decode.wait());
        item->stage = Loading::Stage::Finishing;
        follow(item, item->contentsWanted);
    }
}

std::shared_ptr<AssetSlot> AssetManager::finishLoading(Loading& item) {
    if (item.isDone()) {
        return item.slot;
    }
    const auto keep = loading_.find(item.entry.path);
    const LoadingPointer self = keep != loading_.end() ? keep->second : nullptr;
    // From here on, the slot stands for the asset, also for assets that it loads itself.
    loading_.erase(item.entry.path);
    std::erase_if(loadingOrder_, [&](const LoadingPointer& other) { return other.get() == &item; });
    item.slot = addSlot(item.entry, item.typeName, item.requester, [&](AssetSlot& slot) -> Result<void> {
        if (item.stage == Loading::Stage::Reading) {
            MUTT_TRY_ASSIGN(const std::vector<std::byte> bytes, item.read.wait());
            const ErasedLoader* loader = findLoader(item.entry.importer);
            if (!loader) {
                return Error(ErrorCode::Unsupported, "no loader reads this kind of file");
            }
            item.take(readAsset(*loader, item.entry, bytes));
        } else if (item.stage == Loading::Stage::Decoding) {
            item.take(item.decode.wait());
        }
        slot.sources_ = std::move(item.sources);
        auto result = finishInto(slot, std::move(*item.decoded), *this);
        if (!result) {
            item.error = std::format("could not load {}: {}", item.entry.path, result.error().text());
        }
        return result;
    });
    item.stage = Loading::Stage::Done;
    item.decoded.reset();
    item.needs.clear();
    if (self && item.contentsWanted && !item.contentsFollowed) {
        follow(self, true);
    }
    return item.slot;
}

void AssetManager::finishSome(const LoadLimits& limits) {
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    const auto isOver = [&] { return std::chrono::duration<double>(Clock::now() - start).count() >= limits.seconds; };
    UploadBudget budget{limits.uploadBytes, limits.uploadBytes};
    std::unordered_set<const Loading*> prepared;
    for (bool progress = true; progress;) {
        progress = false;
        bool busy = false;
        // A copy, because finishing one can finish others or start new ones.
        const std::vector<LoadingPointer> items = loadingOrder_;
        for (const LoadingPointer& item : items) {
            if (item->isDone()) {
                continue;
            }
            const bool isWaiting =
                std::ranges::any_of(item->needs, [](const LoadingPointer& other) { return !other->isDone(); });
            if (item->stage != Loading::Stage::Finishing) {
                busy = true;
                continue;
            }
            if (isWaiting) {
                continue;
            }
            if (*item->decoded) {
                if (!prepared.insert(item.get()).second) {
                    busy = true;
                    continue;
                }
                auto ready = (*item->decoded)->prepare(budget);
                if (ready && !*ready) {
                    busy = true;
                    if (isOver()) {
                        return;
                    }
                    continue;
                }
                if (!ready) {
                    item->decoded.emplace(std::move(ready).error());
                }
            }
            finishLoading(*item);
            progress = true;
            if (isOver()) {
                return;
            }
        }
        if (!progress && !busy) {
            // What is left waits for each other. Finishing one of them reports the circle.
            const auto stuck = std::ranges::find_if(items, [](const LoadingPointer& item) { return !item->isDone(); });
            if (stuck != items.end()) {
                finishLoading(**stuck);
                progress = !isOver();
            }
        }
    }
}

void AssetManager::forgetUnwanted() {
    bool cancelled = false;
    for (const auto& load : loads_) {
        if (load->cancelled_) {
            cancelled = true;
            // What is finished stays loaded.
            std::erase_if(load->items_->list, [](const LoadingPointer& item) { return !item->isDone(); });
        }
    }
    if (!cancelled) {
        return;
    }
    std::erase_if(loads_, [](const auto& load) { return load->cancelled_; });
    std::erase_if(loadingOrder_, [&](const LoadingPointer& item) {
        const bool wanted = std::ranges::any_of(
            loads_, [&](const auto& load) { return load->items_->known.contains(item.get()); });
        if (!wanted) {
            item->cancel();
            loading_.erase(item->entry.path);
        }
        return !wanted;
    });
}

void AssetManager::updateLoading(const LoadLimits& limits) {
    MUTT_ASSERT_MAIN_THREAD();
    jobs_->poll();
    if (loads_.empty()) {
        return;
    }
    forgetUnwanted();
    for (const LoadingPointer& item : std::vector(loadingOrder_)) {
        advance(item);
    }
    finishSome(limits);
    for (const auto& load : loads_) {
        double all = 0.0;
        double done = 0.0;
        bool ready = true;
        for (const LoadingPointer& item : load->items_->list) {
            // Files without content count a little.
            const double bytes = static_cast<double>(item->bytes) + 1.0;
            all += bytes;
            done += item->isDone() ? bytes : item->stage == Loading::Stage::Reading ? 0.0 : bytes / 2;
            ready = ready && item->isDone();
        }
        load->ready_ = ready;
        load->progress_ = ready ? 1.0f : std::max(load->progress_, static_cast<float>(done / all));
        if (ready) {
            for (const LoadingPointer& item : load->items_->list) {
                if (!item->error.empty()) {
                    load->errors_.push_back(item->error);
                }
            }
        }
    }
    std::erase_if(loads_, [](const auto& load) { return load->ready_; });
}

void AssetManager::restartLoading(const std::unordered_map<std::string, std::string>& moved,
                                  const std::function<bool(const AssetEntry&, const AssetEntry&)>& isSame) {
    loading_.clear();
    std::erase_if(loadingOrder_, [&](const LoadingPointer& item) {
        const auto target = moved.find(item->entry.path);
        const AssetEntry* entry = index_.find(target != moved.end() ? target->second : item->entry.path);
        if (item->entry.path.starts_with("engine://")) {
            loading_.emplace(item->entry.path, item);
            return false;
        }
        if (!entry || typeOf(entry->path) != item->typeName) {
            item->cancel();
            const Error error(ErrorCode::NotFound, "the file was removed while it was loading");
            report({item->entry.id, item->entry.path}, item->typeName, error, item->requester);
            item->error = std::format("could not load {}: {}", item->entry.path, error.text());
            item->slot = addMissing({item->entry.id, item->entry.path}, item->typeName);
            item->stage = Loading::Stage::Done;
            return true;
        }
        // What is being imported can be made of other files, which could be what has changed.
        const ErasedLoader* loader = findLoader(entry->importer);
        const bool same = isSame(item->entry, *entry) && entry->path == item->entry.path &&
                          (!loader || loader->import.version == 0);
        item->entry = *entry;
        if (!same) {
            item->cancel();
            item->decoded.reset();
            item->contentsFollowed = false;
            startReading(*item);
        }
        loading_.emplace(item->entry.path, item);
        return false;
    });
}

void LoadContext::preload(const collie::AssetReference& reference) {
    const auto entry = manager_.resolve(reference, manager_.typeOf(reference.id && manager_.index_.find(reference.id)
                                                                       ? manager_.index_.find(reference.id)->path
                                                                       : reference.path));
    if (entry) {
        if (const auto it = manager_.byPath_.find(entry->path); it != manager_.byPath_.end()) {
            const std::shared_ptr<AssetSlot>& other = *manager_.slots_.get(it->second);
            std::unordered_set<const AssetSlot*> seen;
            const auto needsThis = [&](const auto& self, const AssetSlot& slot) -> bool {
                return &slot == &slot_ || (seen.insert(&slot).second &&
                                           std::ranges::any_of(slot.dependencies_, [&](const auto& dependency) {
                                               return self(self, *dependency);
                                           }));
            };
            if (other->loading_ || needsThis(needsThis, *other)) {
                return;
            }
        }
    }
    const std::string type = entry ? manager_.typeOf(entry->path) : std::string();
    if (auto slot = manager_.loadUntyped(reference, type, slot_.path())) {
        slot_.dependencies_.push_back(std::move(slot));
    }
}

}  // namespace mutt::labrador
