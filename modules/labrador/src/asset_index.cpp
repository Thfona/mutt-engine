#include "mutt/labrador/asset_index.h"

#include <algorithm>
#include <format>
#include <optional>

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
    return entry;
}

class Scanner {
public:
    Scanner(const FileSystem& files, const std::string& folder, const AssetIndex::ImporterForExtension& importerFor)
        : files_(files), folder_(folder), importerFor_(importerFor) {}

    std::vector<AssetEntry> entries;

    Result<void> scanFolder(const std::string& relative) {
        MUTT_TRY_ASSIGN(const auto items, files_.list(relative.empty() ? folder_ : joinPath(folder_, relative)));
        for (const FolderEntry& item : items) {
            const std::string path = relative.empty() ? item.name : joinPath(relative, item.name);
            // Hidden folders hold caches and version control.
            if (item.name.starts_with('.')) {
                continue;
            }
            if (item.isFolder) {
                MUTT_TRY(scanFolder(path));
            } else {
                scanFile(path);
            }
        }
        return {};
    }

private:
    void scanFile(const std::string& relative) {
        const std::string extension = extensionOf(relative);
        if (extension.empty() || extension == ".meta") {
            return;
        }
        const std::string importer = importerFor_(extension);
        if (importer.empty()) {
            return;
        }
        const std::string path = "res://" + relative;
        const std::string metaFile = joinPath(folder_, relative) + ".meta";
        auto entry = files_.isFile(metaFile) ? readMeta(metaFile) : createMeta(metaFile, importer);
        if (!entry) {
            MUTT_LOG_ERROR("labrador", "{} is left out: {}", path, entry.error().text());
            return;
        }
        entry->path = path;
        entries.push_back(std::move(entry).value());
    }

    Result<AssetEntry> readMeta(const std::string& file) const {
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
            return std::move(entry).error().withContext("invalid file " + file);
        }
        return entry;
    }

    Result<AssetEntry> createMeta(const std::string& file, const std::string& importer) const {
        AssetEntry entry{Id128::random(), {}, importer, {}};
        collie::Object meta = collie::makeFile("mutt.meta", metaVersion);
        meta.set("id", entry.id.toString());
        meta.set("importer", importer);
        meta.set("settings", collie::Object());
        MUTT_TRY_ASSIGN(const std::string text, collie::write(std::move(meta)));
        MUTT_TRY(files_.writeAtomic(file, text));
        return entry;
    }

    const FileSystem& files_;
    const std::string& folder_;
    const AssetIndex::ImporterForExtension& importerFor_;
};

}  // namespace

void AssetIndex::add(AssetEntry entry) {
    if (entry.id) {
        byId_.emplace(entry.id, entry.path);
    }
    byLowerCasePath_.emplace(lowerCase(entry.path), entry.path);
    std::string path = entry.path;
    entries_.insert_or_assign(std::move(path), std::move(entry));
}

Result<AssetIndex> AssetIndex::scan(const FileSystem& files, const std::string& projectFolder,
                                    const ImporterForExtension& importerFor) {
    Scanner scanner(files, projectFolder, importerFor);
    MUTT_TRY(scanner.scanFolder(""));
    // The first path alphabetically keeps an ID that is used twice.
    std::ranges::sort(scanner.entries, {}, &AssetEntry::path);
    AssetIndex index;
    for (AssetEntry& entry : scanner.entries) {
        if (const AssetEntry* other = index.find(entry.id)) {
            MUTT_LOG_ERROR("labrador",
                           "{} and {} have the same ID, probably because one is a copy of the other. Delete {}.meta to "
                           "give it a new ID",
                           other->path, entry.path, entry.path);
            entry.id = {};
        }
        index.add(std::move(entry));
    }
    return index;
}

Result<AssetIndex> AssetIndex::load(const FileSystem& files, const std::string& projectFolder) {
    const std::string file = joinPath(projectFolder, relativePath);
    if (!files.isFile(file)) {
        return Error(ErrorCode::NotFound,
                     std::format("the project has no asset index at {}. Create it with: whippet --project \"{}\" "
                                 "--build-index",
                                 file, projectFolder));
    }
    AssetIndex index;
    auto result = [&]() -> Result<void> {
        MUTT_TRY_ASSIGN(const std::string text, files.readText(file));
        MUTT_TRY_ASSIGN(const collie::Object object, collie::parseFile(text, "mutt.index", indexVersion));
        const collie::Value* assets = object.find("assets");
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
        return {};
    }();
    if (!result) {
        return std::move(result).error().withContext("invalid asset index " + file);
    }
    return index;
}

Result<void> AssetIndex::save(const FileSystem& files, const std::string& projectFolder) const {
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
    collie::Object file = collie::makeFile("mutt.index", indexVersion);
    file.set("assets", std::move(assets));
    MUTT_TRY_ASSIGN(const std::string text, collie::write(std::move(file)));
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
