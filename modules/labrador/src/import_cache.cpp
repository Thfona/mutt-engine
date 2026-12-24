#include <algorithm>
#include <format>

#include "import_file.h"
#include "mutt/basenji/id.h"
#include "mutt/beagle/log.h"
#include "mutt/labrador/asset_manager.h"

// The import step and its cache. See docs/specs/labrador.md §4.1.

namespace mutt::labrador {
namespace {

constexpr std::string_view cacheFolder = ".mutt-cache/imported";

std::span<const std::byte> bytesOf(std::string_view text) { return std::as_bytes(std::span(text)); }

}  // namespace

bool AssetManager::belongsInGames(std::string_view path) const {
    const AssetEntry* entry = index_.find(path);
    const ErasedLoader* loader = entry ? findLoader(entry->importer) : nullptr;
    return !loader || loader->belongsInGames;
}

AssetManager::ReadAsset AssetManager::readAsset(const ErasedLoader& loader, const AssetEntry& entry,
                                                std::span<const std::byte> bytes) const {
    if (loader.import.version == 0) {
        return {loader.decode(bytes, entry.settings)};
    }
    std::vector<std::string> sources;
    auto imported = importAsset(loader, entry, bytes, sources);
    return {imported ? loader.decode(*imported, entry.settings) : Result<Decoded>(std::move(imported).error()),
            std::move(sources)};
}

bool AssetManager::isCurrent(const std::map<std::string, std::string>& hashes) const {
    return std::ranges::all_of(hashes, [&](const auto& file) {
        const auto bytes = readFile(file.first);
        return file.second == (bytes ? contentHash(*bytes) : std::string());
    });
}

Result<std::vector<std::byte>> AssetManager::importAsset(const ErasedLoader& loader, const AssetEntry& entry,
                                                         std::span<const std::byte> bytes,
                                                         std::vector<std::string>& sources) const {
    if (isImportFile(bytes)) {  // in an exported game
        MUTT_TRY_ASSIGN(ImportFile file, readImportFile(bytes));
        if (file.importer != loader.importer || file.version != loader.import.version) {
            return Error(ErrorCode::UnsupportedVersion, "it was imported by another version of the engine");
        }
        return std::move(file.content);
    }
    MUTT_TRY_ASSIGN(std::string settings, collie::write(entry.settings));
    ImportFile file{.importer = loader.importer,
                    .version = loader.import.version,
                    .source = contentHash(bytes),
                    .settings = contentHash(bytesOf(settings))};
    // One file for each asset, so that the cache does not grow with every change.
    const std::string folder = newfoundland::joinPath(folders_.project, cacheFolder);
    const std::string cached = newfoundland::joinPath(folder, contentHash(bytesOf(entry.path)));
    const auto nameSources = [&sources](const std::map<std::string, std::string>& files) {
        for (const auto& [path, hash] : files) {
            sources.push_back(path);
        }
    };
    if (files_.isFile(cached)) {
        const auto old = files_.read(cached);
        auto before = old ? readImportFile(*old) : Result<ImportFile>(old.error());
        if (before && before->importer == file.importer && before->version == file.version &&
            before->source == file.source && before->settings == file.settings && isCurrent(before->files)) {
            nameSources(before->files);
            return std::move(before->content);
        }
    }

    const std::string work = cached + "." + Id64::random().toString() + ".tmp";
    ImportContext context(
        entry.path, [this](const std::string& path) { return readFile(path); },
        [&]() -> Result<std::string> {
            MUTT_TRY(files_.createFolder(work));
            return work;
        });
    auto imported = loader.import.import(bytes, entry.settings, context);
    if (files_.isFolder(work)) {
        if (const auto removed = files_.removeAll(work); !removed) {
            MUTT_LOG_WARN("labrador", "a folder of the cache is left: {}", removed.error().text());
        }
    }
    nameSources(context.files());
    if (!imported) {
        return imported;
    }
    file.files = context.files();
    file.content = std::move(imported).value();
    const auto saved = [&]() -> Result<void> {
        MUTT_TRY_ASSIGN(const std::vector<std::byte> text, writeImportFile(file));
        MUTT_TRY(files_.createFolder(folder));
        return files_.writeAtomic(cached, text);
    }();
    if (!saved) {
        MUTT_LOG_WARN("labrador", "{} was imported, but the result could not be kept: {}", entry.path,
                      saved.error().text());
    }
    return std::move(file.content);
}

Result<std::optional<std::vector<std::byte>>> AssetManager::importForGame(const std::string& path) const {
    const AssetEntry* entry = index_.find(path);
    const ErasedLoader* loader = entry ? findLoader(entry->importer) : nullptr;
    if (!loader || loader->import.version == 0) {
        return std::optional<std::vector<std::byte>>();
    }
    MUTT_TRY_ASSIGN(const std::vector<std::byte> bytes, readFile(path));
    std::vector<std::string> sources;
    MUTT_TRY_ASSIGN(std::vector<std::byte> imported, importAsset(*loader, *entry, bytes, sources));
    ImportFile file{.importer = loader->importer, .version = loader->import.version};
    MUTT_TRY_ASSIGN(file.content, loader->import.forGames(std::move(imported)));
    MUTT_TRY_ASSIGN(std::vector<std::byte> result, writeImportFile(file));
    return std::optional(std::move(result));
}

}  // namespace mutt::labrador
