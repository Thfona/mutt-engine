#pragma once

#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>

#include "mutt/basenji/id.h"
#include "mutt/basenji/result.h"
#include "mutt/collie/value.h"
#include "mutt/newfoundland/file_system.h"

// Maps asset IDs to paths and settings. See docs/specs/labrador.md §2.

namespace mutt::labrador {

struct AssetEntry {
    Id128 id;  // empty if another asset has the same ID
    std::string path;
    std::string importer;
    collie::Object settings;
};

class AssetIndex {
public:
    // Chooses the importer for a file extension. An empty result means that the file is not an asset.
    using ImporterForExtension = std::function<std::string(std::string_view extension)>;

    static constexpr std::string_view relativePath = ".mutt-cache/assets.index";

    // Reads every asset's .meta file and creates the missing ones. Problems with single files are logged.
    static Result<AssetIndex> scan(const newfoundland::FileSystem& files, const std::string& projectFolder,
                                   const ImporterForExtension& importerFor);
    static Result<AssetIndex> load(const newfoundland::FileSystem& files, const std::string& projectFolder);
    Result<void> save(const newfoundland::FileSystem& files, const std::string& projectFolder) const;

    const AssetEntry* find(Id128 id) const;
    const AssetEntry* find(std::string_view path) const;
    // The entry whose path differs only in upper and lower case.
    const AssetEntry* findIgnoringCase(std::string_view path) const;

    // Sorted by path.
    const std::map<std::string, AssetEntry, std::less<>>& entries() const { return entries_; }

private:
    void add(AssetEntry entry);

    std::map<std::string, AssetEntry, std::less<>> entries_;
    std::unordered_map<Id128, std::string> byId_;
    std::unordered_map<std::string, std::string> byLowerCasePath_;
};

}  // namespace mutt::labrador
