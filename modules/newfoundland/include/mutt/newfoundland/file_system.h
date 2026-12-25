#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mutt/basenji/result.h"

namespace mutt::newfoundland {

struct FolderEntry {
    std::string name;
    bool isFolder = false;
    std::uint64_t size = 0;
    std::int64_t modifiedNs = 0;
};

// Changes whenever a file is written, in practice.
struct FileStamp {
    std::uint64_t size = 0;
    std::int64_t modifiedNs = 0;
    friend bool operator==(const FileStamp&, const FileStamp&) = default;
};

// Nobody else can lock the same file while this exists. The system also releases it if the program stops unexpectedly.
class FileLock {
public:
    ~FileLock();
    FileLock(const FileLock&) = delete;
    FileLock& operator=(const FileLock&) = delete;

private:
    friend class FileSystem;
    explicit FileLock(std::intptr_t file) : file_(file) {}
    std::intptr_t file_;
};

// Writes a new file piece by piece, for files that are too large to be in memory. If it goes away before `finish`, the
// file is removed.
class FileWriter {
public:
    ~FileWriter();
    FileWriter(const FileWriter&) = delete;
    FileWriter& operator=(const FileWriter&) = delete;
    Result<void> write(std::span<const std::byte> bytes);
    Result<void> finish();

private:
    friend class FileSystem;
    FileWriter(std::string path, void* stream) : path_(std::move(path)), stream_(stream) {}
    std::string path_;
    void* stream_;
};

// Real files. Paths are UTF-8 with forward slashes on every platform. Virtual paths such as res:// belong to Labrador.
class FileSystem {
public:
    Result<std::vector<std::byte>> read(const std::string& path) const;
    Result<std::string> readText(const std::string& path) const;
    // Only some of the bytes. An error if the file ends before.
    Result<std::vector<std::byte>> readPart(const std::string& path, std::uint64_t position, std::uint64_t size) const;

    // Writes a temporary file in the same folder, flushes it to disk, then renames it over the target. If the process
    // stops at any point, the old file or the new file is intact.
    Result<void> writeAtomic(const std::string& path, std::span<const std::byte> bytes) const;
    Result<void> writeAtomic(const std::string& path, std::string_view text) const;

    // Replaces an existing file at once, unlike writeAtomic.
    Result<std::unique_ptr<FileWriter>> create(const std::string& path) const;

    bool isFile(const std::string& path) const;
    bool isFolder(const std::string& path) const;
    // Whether a path is a folder or in it once all links are followed. The path does not have to exist.
    bool isInside(const std::string& path, const std::string& folder) const;
    // Empty if there is no such file.
    std::optional<FileStamp> stamp(const std::string& path) const;
    // Creates the file if it is missing. Unavailable if another program, or this one, holds the lock.
    Result<std::unique_ptr<FileLock>> lock(const std::string& path) const;

    // Entries with their exact names, sorted by name.
    Result<std::vector<FolderEntry>> list(const std::string& folder) const;
    // Also creates missing parents. An existing folder is not an error.
    Result<void> createFolder(const std::string& path) const;
    // Removes a file or an empty folder. A missing path is not an error.
    Result<void> remove(const std::string& path) const;
    // Removes a folder with everything in it, or a file. Links are removed, and not what they point to.
    Result<void> removeAll(const std::string& path) const;
    // Moves or renames a file or a folder within a disk. AlreadyExists if there is something at the target, and NotFound
    // if there is nothing to move.
    Result<void> move(const std::string& from, const std::string& to) const;
    // Copies a file, or a folder with everything in it. The target must not exist.
    Result<void> copy(const std::string& from, const std::string& to) const;

    // Lets the system run the file as a program. Windows decides that by its name, so nothing happens there.
    Result<void> makeExecutable(const std::string& path) const;

    // The platform's folder for a game's saves and logs, without a trailing slash. Created if missing.
    Result<std::string> userDataFolder(const std::string& game) const;
    // The folder containing the program, without a trailing slash.
    std::string programFolder() const;
};

// Joins two parts with exactly one slash.
std::string joinPath(std::string_view folder, std::string_view name);

}  // namespace mutt::newfoundland
