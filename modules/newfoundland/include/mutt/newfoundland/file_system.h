#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "mutt/basenji/result.h"

namespace mutt::newfoundland {

struct FolderEntry {
    std::string name;
    bool isFolder = false;
    std::uint64_t size = 0;
    std::int64_t modifiedNs = 0;
};

// Real files. Paths are UTF-8 with forward slashes on every platform. Virtual paths such as res:// belong to Labrador.
class FileSystem {
public:
    Result<std::vector<std::byte>> read(const std::string& path) const;
    Result<std::string> readText(const std::string& path) const;

    // Writes a temporary file in the same folder, flushes it to disk, then renames it over the target. If the process
    // stops at any point, the old file or the new file is intact.
    Result<void> writeAtomic(const std::string& path, std::span<const std::byte> bytes) const;
    Result<void> writeAtomic(const std::string& path, std::string_view text) const;

    bool isFile(const std::string& path) const;
    bool isFolder(const std::string& path) const;

    // Entries with their exact names, sorted by name.
    Result<std::vector<FolderEntry>> list(const std::string& folder) const;
    // Also creates missing parents. An existing folder is not an error.
    Result<void> createFolder(const std::string& path) const;
    // Removes a file or an empty folder. A missing path is not an error.
    Result<void> remove(const std::string& path) const;

    // The platform's folder for a game's saves and logs, without a trailing slash. Created if missing.
    Result<std::string> userDataFolder(const std::string& game) const;
    // The folder containing the program, without a trailing slash.
    std::string programFolder() const;
};

// Joins two parts with exactly one slash.
std::string joinPath(std::string_view folder, std::string_view name);

}  // namespace mutt::newfoundland
