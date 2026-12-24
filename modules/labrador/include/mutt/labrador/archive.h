#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "mutt/basenji/result.h"
#include "mutt/labrador/asset_index.h"
#include "mutt/newfoundland/file_system.h"

// One file with all files of a game. See docs/specs/bernard.md §4.2.

namespace mutt::labrador {

class Archive {
public:
    static constexpr std::string_view fileName = "game.pack";

    // Reads the list of files and checks that they are all there.
    static Result<Archive> open(const newfoundland::FileSystem& files, std::string path);

    // Paths are relative, such as "sprites/hero.png". Any thread may read.
    Result<std::vector<std::byte>> read(std::string_view path) const;
    Result<std::string> readText(std::string_view path) const;
    // NotFound if there is no such file.
    Result<std::uint64_t> sizeOf(std::string_view path) const;
    const AssetIndex& index() const { return index_; }

private:
    struct Place {
        std::uint64_t position = 0;
        std::uint64_t size = 0;
    };
    const newfoundland::FileSystem* files_ = nullptr;
    std::string path_;
    std::map<std::string, Place, std::less<>> places_;
    AssetIndex index_;
};

struct ArchiveSource {
    std::string path;  // in the archive
    std::string file;  // where it is now. If empty, the text is the content
    std::string text{};
};

// The function is called before each file with its number, and stops the work by returning false.
Result<void> writeArchive(const newfoundland::FileSystem& files, const std::string& path,
                          const std::vector<ArchiveSource>& sources, const AssetIndex& index,
                          const std::function<bool(std::size_t)>& proceed = {});

}  // namespace mutt::labrador
