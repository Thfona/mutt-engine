#include "mutt/labrador/asset_index.h"

#include <algorithm>
#include <chrono>
#include <format>
#include <memory>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

#include "mutt/beagle/log.h"
#include "mutt/labrador/virtual_path.h"

namespace mutt::labrador {
namespace {

using namespace newfoundland;

constexpr int metaVersion = 1;
constexpr int indexVersion = 1;

std::string lowerCase(std::string_view text) {
    std::string result(text);
    std::ranges::transform(result, result.begin(),
                           [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    return result;
}

// Reads the entries that .meta files and the index have in common.
Result<AssetEntry> readEntry(const collie::Object& object) {
    AssetEntry entry;
    if (const collie::Value* id = object.find("id")) {
        const std::string* text = id->asString();
        const auto parsed = text ? Id128::parse(*text) : std::nullopt;
        if (!parsed) {
            return Error(ErrorCode::InvalidData, "\"id\" must be 32 lowercase hex digits");
        }
        entry.id = *parsed;
    }
    const collie::Value* importer = object.find("importer");
    if (!importer || !importer->asString()) {
        return Error(ErrorCode::InvalidData, "\"importer\" is missing");
    }
    entry.importer = *importer->asString();
    if (const collie::Value* settings = object.find("settings")) {
        if (!settings->asObject()) {
            return Error(ErrorCode::InvalidData, "\"settings\" must be an object");
        }
        entry.settings = *settings->asObject();
    }
    if (const collie::Value* origin = object.find("origin")) {
        const collie::Object* fields = origin->asObject();
        const collie::Value* file = fields ? fields->find("file") : nullptr;
        const collie::Value* hash = fields ? fields->find("hash") : nullptr;
        if (!file || !file->asString() || !hash || !hash->asString()) {
            return Error(ErrorCode::InvalidData, "\"origin\" must have \"file\" and \"hash\"");
        }
        entry.origin = {*file->asString(), *hash->asString()};
    }
    return entry;
}

Result<void> readFolder(const FileSystem& files, const std::string& root, const std::string& relative,
                        ProjectListing& listing) {
    MUTT_TRY_ASSIGN(const auto items, files.list(relative.empty() ? root : joinPath(root, relative)));
    for (const FolderEntry& item : items) {
        // Hidden folders hold caches and version control.
        if (item.name.starts_with('.')) {
            continue;
        }
        std::string path = relative.empty() ? item.name : joinPath(relative, item.name);
        if (!item.isFolder) {
            listing.files.emplace(std::move(path), FileStamp{item.size, item.modifiedNs});
        } else if (auto read = readFolder(files, root, path, listing); read) {
            listing.folders.insert(std::move(path));
        } else if (files.isFolder(joinPath(root, path))) {
            return read;  // otherwise it was deleted in the meantime
        }
    }
    return {};
}

constexpr std::string_view metaExtension = ".meta";

}  // namespace

std::string metaText(const AssetEntry& entry) {
    collie::Object meta = collie::makeFile("mutt.meta", metaVersion);
    meta.set("id", entry.id.toString());
    meta.set("importer", entry.importer);
    meta.set("settings", entry.settings);
    if (!entry.origin.file.empty()) {
        collie::Object origin;
        origin.set("file", entry.origin.file);
        origin.set("hash", entry.origin.hash);
        meta.set("origin", std::move(origin));
    }
    // Settings came from a file or from properties, so they can be written.
    return collie::write(std::move(meta)).value();
}

void AssetIndex::add(AssetEntry entry) {
    if (entry.id) {
        byId_.emplace(entry.id, entry.path);
    }
    byLowerCasePath_.emplace(lowerCase(entry.path), entry.path);
    std::string path = entry.path;
    entries_.insert_or_assign(std::move(path), std::move(entry));
}

Result<ProjectListing> ProjectListing::read(const FileSystem& files, const std::string& projectFolder) {
    ProjectListing listing;
    MUTT_TRY(readFolder(files, projectFolder, "", listing));
    return listing;
}

class IndexBuilder {
public:
    IndexBuilder(const FileSystem& files, const std::string& folder, const AssetIndex* previous, MetaFiles create)
        : files_(files), folder_(folder), previous_(previous), create_(create) {}

    AssetIndex build(ProjectListing& listing, const AssetIndex::ImporterForExtension& importerFor) {
        std::vector<std::pair<std::string, FileStamp>> created;
        for (const auto& [relative, stamp] : listing.files) {
            const std::string extension = extensionOf(relative);
            if (extension == metaExtension) {
                const std::string source = relative.substr(0, relative.size() - metaExtension.size());
                if (!listing.files.contains(source)) {
                    report(beagle::Severity::Warning,
                           std::format("res://{} belongs to a file that is gone. It is kept, in case the file returns",
                                       relative));
                }
                continue;
            }
            const std::string importer = extension.empty() ? std::string() : importerFor(extension);
            if (importer.empty()) {
                continue;
            }
            std::string metaPath = relative + std::string(metaExtension);
            const auto existing = listing.files.find(metaPath);
            if (existing == listing.files.end() && !files_.isFile(joinPath(folder_, relative))) {
                continue;  // deleted since the folder was read
            }
            AssetIndex::Meta meta = existing != listing.files.end() ? read(metaPath, existing->second, stamp)
                                                                    : create(metaPath, importer);
            meta.source = stamp;
            if (meta.entry) {
                AssetEntry entry = *meta.entry;
                entry.path = "res://" + relative;
                addUnique(std::move(entry));
            } else {
                report(beagle::Severity::Error, std::format("res://{} is left out: {}", relative, meta.problem));
            }
            if (existing == listing.files.end() && meta.entry && meta.stamp != FileStamp{}) {
                created.emplace_back(metaPath, meta.stamp);
            }
            index_.metas_.emplace(std::move(metaPath), std::move(meta));
        }
        listing.files.insert(created.begin(), created.end());
        return std::move(index_);
    }

private:
    // Files come in order, so the first path alphabetically keeps an ID that is used twice.
    void addUnique(AssetEntry entry) {
        if (const AssetEntry* other = index_.find(entry.id)) {
            report(beagle::Severity::Error,
                   std::format("{} and {} have the same ID, probably because one is a copy of the other. Delete {}.meta "
                               "to give it a new ID",
                               other->path, entry.path, entry.path));
            entry.id = {};
        }
        index_.add(std::move(entry));
    }

    void report(beagle::Severity severity, std::string problem) {
        if (!previous_ || !previous_->problems_.contains(problem)) {
            beagle::logger().write(severity, "labrador", problem);
        }
        index_.problems_.insert(std::move(problem));
    }

    AssetIndex::Meta read(const std::string& relative, FileStamp stamp, FileStamp source) const {
        if (previous_) {
            const auto known = previous_->metas_.find(relative);
            // .meta files that were made together look the same from outside, so two that were exchanged are only noticed
            // by their sources.
            if (known != previous_->metas_.end() && known->second.stamp == stamp && known->second.source == source) {
                return known->second;
            }
        }
        const std::string file = joinPath(folder_, relative);
        auto entry = [&]() -> Result<AssetEntry> {
            MUTT_TRY_ASSIGN(const std::string text, files_.readText(file));
            MUTT_TRY_ASSIGN(const collie::Object meta, collie::parseFile(text, "mutt.meta", metaVersion));
            MUTT_TRY_ASSIGN(AssetEntry result, readEntry(meta));
            if (!result.id) {
                return Error(ErrorCode::InvalidData, "\"id\" is missing");
            }
            return result;
        }();
        if (!entry) {
            return {stamp, std::nullopt, std::move(entry).error().withContext("invalid file " + file).text()};
        }
        return {stamp, std::move(entry).value()};
    }

    AssetIndex::Meta create(const std::string& relative, const std::string& importer) {
        AssetEntry entry{Id128::random(), {}, importer, {}};
        const std::string file = joinPath(folder_, relative);
        if (create_ == MetaFiles::None || (create_ == MetaFiles::Inside && !files_.isInside(file, folder_))) {
            if (previous_) {
                const auto known = previous_->metas_.find(relative);
                if (known != previous_->metas_.end() && known->second.entry) {
                    entry = *known->second.entry;
                }
            }
            return {{}, std::move(entry)};
        }
        // Another program may do the same right now, and an asset must not get two IDs.
        if (!lock_) {
            lock_ = waitForLock();
        }
        if (const auto stamp = files_.stamp(file)) {
            return read(relative, *stamp, {});
        }
        if (const auto written = files_.writeAtomic(file, metaText(entry)); !written) {
            return {{}, std::nullopt, written.error().text()};
        }
        return {files_.stamp(file).value_or(FileStamp{}), std::move(entry)};
    }

    // Nothing if this is not possible, such as in a folder that cannot be written to. That is reported elsewhere.
    std::unique_ptr<FileLock> waitForLock() const {
        const std::string file = joinPath(folder_, ".mutt-cache/scan.lock");
        if (!files_.createFolder(file.substr(0, file.rfind('/')))) {
            return nullptr;
        }
        for (int i = 0; i < 1000; ++i) {
            auto lock = files_.lock(file);
            if (lock) {
                return std::move(lock).value();
            }
            if (lock.error().code() != ErrorCode::Unavailable) {
                return nullptr;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return nullptr;
    }

    const FileSystem& files_;
    const std::string& folder_;
    const AssetIndex* previous_;
    MetaFiles create_;
    std::unique_ptr<FileLock> lock_;  // while .meta files are made
    AssetIndex index_;
};

AssetIndex AssetIndex::build(const FileSystem& files, const std::string& projectFolder, ProjectListing& listing,
                             const ImporterForExtension& importerFor, const AssetIndex* previous,
                             MetaFiles create) {
    return IndexBuilder(files, projectFolder, previous, create).build(listing, importerFor);
}

Result<AssetIndex> AssetIndex::load(const FileSystem& files, const std::string& projectFolder) {
    const std::string file = joinPath(projectFolder, relativePath);
    if (!files.isFile(file)) {
        return Error(ErrorCode::NotFound,
                     std::format("the project has no asset index at {}. Create it with: whippet --project \"{}\" "
                                 "--build-index",
                                 file, projectFolder));
    }
    auto result = [&]() -> Result<AssetIndex> {
        MUTT_TRY_ASSIGN(const std::string text, files.readText(file));
        MUTT_TRY_ASSIGN(const collie::Object object, collie::parseFile(text, "mutt.index", indexVersion));
        return fromObject(object);
    }();
    if (!result) {
        return std::move(result).error().withContext("invalid asset index " + file);
    }
    return result;
}

Result<AssetIndex> AssetIndex::fromObject(const collie::Object& file) {
    AssetIndex index;
    const collie::Value* assets = file.find("assets");
    if (!assets || !assets->asArray()) {
        return Error(ErrorCode::InvalidData, "\"assets\" is missing");
    }
    for (const collie::Value& item : *assets->asArray()) {
        const collie::Object* fields = item.asObject();
        const collie::Value* path = fields ? fields->find("path") : nullptr;
        if (!path || !path->asString()) {
            return Error(ErrorCode::InvalidData, "an asset has no \"path\"");
        }
        MUTT_TRY_ASSIGN(AssetEntry entry, readEntry(*fields));
        entry.path = *path->asString();
        index.add(std::move(entry));
    }
    return index;
}

AssetIndex AssetIndex::of(std::vector<AssetEntry> entries) {
    AssetIndex index;
    for (AssetEntry& entry : entries) {
        index.add(std::move(entry));
    }
    return index;
}

collie::Object AssetIndex::toObject(std::string_view format) const {
    collie::Array assets;
    for (const auto& [path, entry] : entries_) {
        collie::Object item;
        if (entry.id) {
            item.set("id", entry.id.toString());
        }
        item.set("path", path);
        item.set("importer", entry.importer);
        item.set("settings", entry.settings);
        assets.emplace_back(std::move(item));
    }
    collie::Object file = collie::makeFile(format, indexVersion);
    file.set("assets", std::move(assets));
    return file;
}

Result<void> AssetIndex::save(const FileSystem& files, const std::string& projectFolder) const {
    MUTT_TRY_ASSIGN(const std::string text, collie::write(toObject("mutt.index")));
    const std::string path = joinPath(projectFolder, relativePath);
    MUTT_TRY(files.createFolder(path.substr(0, path.rfind('/'))));
    return files.writeAtomic(path, text);
}

const AssetEntry* AssetIndex::find(Id128 id) const {
    const auto it = byId_.find(id);
    return it != byId_.end() ? find(it->second) : nullptr;
}

const AssetEntry* AssetIndex::find(std::string_view path) const {
    const auto it = entries_.find(path);
    return it != entries_.end() ? &it->second : nullptr;
}

const AssetEntry* AssetIndex::findIgnoringCase(std::string_view path) const {
    const auto it = byLowerCasePath_.find(lowerCase(path));
    return it != byLowerCasePath_.end() ? find(it->second) : nullptr;
}

}  // namespace mutt::labrador
