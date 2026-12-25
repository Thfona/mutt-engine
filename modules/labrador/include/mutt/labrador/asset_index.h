#pragma once

#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "mutt/basenji/id.h"
#include "mutt/basenji/result.h"
#include "mutt/collie/value.h"
#include "mutt/newfoundland/file_system.h"

// Maps asset IDs to paths and settings. See docs/specs/labrador.md §2.

namespace mutt::labrador {

// Which file of another program an asset was made of, for importing it again. Only known while a project is developed.
struct AssetOrigin {
    std::string file{};  // seen from the project folder. Empty for an asset that was not made of another file
    std::string hash{};  // of the asset when it was made
    friend bool operator==(const AssetOrigin&, const AssetOrigin&) = default;
};

struct AssetEntry {
    Id128 id;  // empty if another asset has the same ID
    std::string path;
    std::string importer;
    collie::Object settings;
    AssetOrigin origin{};
    friend bool operator==(const AssetEntry&, const AssetEntry&) = default;
};

// Everything in a project folder except what is hidden, with paths such as "sprites/hero.png".
struct ProjectListing {
    std::map<std::string, newfoundland::FileStamp, std::less<>> files;
    std::set<std::string, std::less<>> folders;
    friend bool operator==(const ProjectListing&, const ProjectListing&) = default;

    static Result<ProjectListing> read(const newfoundland::FileSystem& files, const std::string& projectFolder);
};

// The content of a .meta file.
std::string metaText(const AssetEntry& entry);

// Which missing .meta files are created.
enum class MetaFiles {
    All,
    Inside,  // not behind a link that leads out of the project
    None,
};

class AssetIndex {
public:
    // Chooses the importer for a file extension. An empty result means that the file is not an asset.
    using ImporterForExtension = std::function<std::string(std::string_view extension)>;

    static constexpr std::string_view relativePath = ".mutt-cache/assets.index";

    // Reads every asset's .meta file and creates the missing ones, which are added to the listing. Problems with single
    // files are logged. With an earlier index, only what changed since then is read and logged. Assets
    // whose .meta file is not created have an ID that lasts as long as the index and those made from it.
    static AssetIndex build(const newfoundland::FileSystem& files, const std::string& projectFolder,
                            ProjectListing& listing, const ImporterForExtension& importerFor,
                            const AssetIndex* previous = nullptr, MetaFiles create = MetaFiles::All);
    static Result<AssetIndex> load(const newfoundland::FileSystem& files, const std::string& projectFolder);
    Result<void> save(const newfoundland::FileSystem& files, const std::string& projectFolder) const;

    // An index of a part of a project.
    static AssetIndex of(std::vector<AssetEntry> entries);
    // The content of a file with this format, which has the list in "assets".
    collie::Object toObject(std::string_view format) const;
    static Result<AssetIndex> fromObject(const collie::Object& file);

    const AssetEntry* find(Id128 id) const;
    const AssetEntry* find(std::string_view path) const;
    // The entry whose path differs only in upper and lower case.
    const AssetEntry* findIgnoringCase(std::string_view path) const;

    // Sorted by path.
    const std::map<std::string, AssetEntry, std::less<>>& entries() const { return entries_; }

private:
    friend class IndexBuilder;
    struct Meta {
        newfoundland::FileStamp stamp;
        std::optional<AssetEntry> entry{};  // without a path. Empty if the file is invalid
        std::string problem{};
        newfoundland::FileStamp source{};  // of the file that it belongs to
    };
    void add(AssetEntry entry);

    std::map<std::string, AssetEntry, std::less<>> entries_;
    std::unordered_map<Id128, std::string> byId_;
    std::unordered_map<std::string, std::string> byLowerCasePath_;
    std::map<std::string, Meta, std::less<>> metas_;
    std::set<std::string, std::less<>> problems_;  // that were logged
};

}  // namespace mutt::labrador
