#include "mutt/newfoundland/file_system.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <exception>
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>

#ifndef _WIN32
#include <sys/stat.h>
#endif

#include "mutt/basenji/id.h"

namespace mutt::newfoundland {
namespace {

Error sdlError(ErrorCode code, const std::string& what) {
    return Error(code, what + ": " + SDL_GetError());
}

std::string withoutTrailingSlash(std::string path) {
    std::ranges::replace(path, '\\', '/');
    while (path.size() > 1 && path.back() == '/') {
        path.pop_back();
    }
    return path;
}

// Windows refuses to open or replace a file for the moment in which another program does so. Both have a short time to
// finish. Other systems never refuse this.
template <class Action>
bool withPatience(Action&& action) {
#ifdef _WIN32
    constexpr int attempts = 40;
#else
    constexpr int attempts = 1;
#endif
    for (int i = 1; !action(); ++i) {
        if (i == attempts) {
            return false;
        }
        SDL_Delay(5);
    }
    return true;
}

}  // namespace

std::string joinPath(std::string_view folder, std::string_view name) {
    while (!folder.empty() && folder.back() == '/') {
        folder.remove_suffix(1);
    }
    while (!name.empty() && name.front() == '/') {
        name.remove_prefix(1);
    }
    std::string path(folder);
    path += '/';
    path += name;
    return path;
}

Result<std::vector<std::byte>> FileSystem::read(const std::string& path) const {
    if (!isFile(path)) {
        return Error(ErrorCode::NotFound, "file not found");
    }
    std::size_t size = 0;
    void* data = nullptr;
    if (!withPatience([&] { return (data = SDL_LoadFile(path.c_str(), &size)) != nullptr; })) {
        return sdlError(ErrorCode::Io, "could not read the file");
    }
    const auto* bytes = static_cast<const std::byte*>(data);
    std::vector<std::byte> result(bytes, bytes + size);
    SDL_free(data);
    return result;
}

Result<std::string> FileSystem::readText(const std::string& path) const {
    MUTT_TRY_ASSIGN(const std::vector<std::byte> bytes, read(path));
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

Result<std::vector<std::byte>> FileSystem::readPart(const std::string& path, std::uint64_t position,
                                                    std::uint64_t size) const {
    const std::unique_ptr<SDL_IOStream, decltype(&SDL_CloseIO)> stream(SDL_IOFromFile(path.c_str(), "rb"), &SDL_CloseIO);
    if (!stream) {
        return sdlError(ErrorCode::NotFound, "could not open " + path);
    }
    // Checked first, because a wrong size must not lead to a huge buffer.
    const Sint64 total = SDL_GetIOSize(stream.get());
    if (total < 0 || position > static_cast<std::uint64_t>(total) ||
        size > static_cast<std::uint64_t>(total) - position) {
        return Error(ErrorCode::InvalidData, path + " is too short");
    }
    std::vector<std::byte> result(static_cast<std::size_t>(size));
    if (size > 0 && (SDL_SeekIO(stream.get(), static_cast<Sint64>(position), SDL_IO_SEEK_SET) < 0 ||
                     SDL_ReadIO(stream.get(), result.data(), result.size()) != result.size())) {
        return sdlError(ErrorCode::Io, "could not read " + path);
    }
    return result;
}

Result<std::unique_ptr<FileWriter>> FileSystem::create(const std::string& path) const {
    SDL_IOStream* stream = SDL_IOFromFile(path.c_str(), "wb");
    if (!stream) {
        return sdlError(ErrorCode::Io, "could not write " + path);
    }
    return std::unique_ptr<FileWriter>(new FileWriter(path, stream));
}

FileWriter::~FileWriter() {
    if (stream_) {
        SDL_CloseIO(static_cast<SDL_IOStream*>(stream_));
        SDL_RemovePath(path_.c_str());
    }
}

Result<void> FileWriter::write(std::span<const std::byte> bytes) {
    if (!bytes.empty() && SDL_WriteIO(static_cast<SDL_IOStream*>(stream_), bytes.data(), bytes.size()) != bytes.size()) {
        return sdlError(ErrorCode::Io, "could not write " + path_);
    }
    return {};
}

Result<void> FileWriter::finish() {
    auto* stream = static_cast<SDL_IOStream*>(std::exchange(stream_, nullptr));
    const bool flushed = SDL_FlushIO(stream);
    std::string reason = flushed ? "" : SDL_GetError();
    const bool closed = SDL_CloseIO(stream);
    if (flushed && closed) {
        return {};
    }
    if (flushed) {
        reason = SDL_GetError();
    }
    SDL_RemovePath(path_.c_str());
    return Error(ErrorCode::Io, "could not write " + path_ + ": " + reason);
}

Result<void> FileSystem::makeExecutable([[maybe_unused]] const std::string& path) const {
#ifndef _WIN32
    if (chmod(path.c_str(), 0755) != 0) {
        return Error(ErrorCode::Io, "could not make " + path + " a program");
    }
#endif
    return {};
}

// Changes are found by the size and the time of a file, and two writes can be faster than the clock of the file system.
// So the new file gets a later time than the one that it replaces.
static void makeNewer(const std::string& file, const std::string& replaced) {
    try {
        const auto native = [](const std::string& path) {
            return std::filesystem::path(std::u8string(path.begin(), path.end()));
        };
        std::error_code missing;
        const auto before = std::filesystem::last_write_time(native(replaced), missing);
        if (!missing && std::filesystem::last_write_time(native(file)) <= before) {
            std::filesystem::last_write_time(native(file), before + std::chrono::milliseconds(1));
        }
    } catch (const std::exception&) {
        // The content counts, and it is there.
    }
}

Result<void> FileSystem::writeAtomic(const std::string& path, std::span<const std::byte> bytes) const {
    const std::string temporary = path + "." + Id64::random().toString() + ".tmp";
    SDL_IOStream* stream = SDL_IOFromFile(temporary.c_str(), "wb");
    if (!stream) {
        return sdlError(ErrorCode::Io, "could not write " + path);
    }
    const bool written = SDL_WriteIO(stream, bytes.data(), bytes.size()) == bytes.size() && SDL_FlushIO(stream);
    std::string reason = written ? "" : SDL_GetError();
    const bool closed = SDL_CloseIO(stream);
    if (written && !closed) {
        reason = SDL_GetError();
    }
    if (written && closed) {
        makeNewer(temporary, path);
        if (withPatience([&] { return SDL_RenamePath(temporary.c_str(), path.c_str()); })) {
            return {};
        }
        reason = SDL_GetError();
    }
    SDL_RemovePath(temporary.c_str());
    return Error(ErrorCode::Io, "could not write " + path + ": " + reason);
}

Result<void> FileSystem::writeAtomic(const std::string& path, std::string_view text) const {
    return writeAtomic(path, std::as_bytes(std::span(text.data(), text.size())));
}

bool FileSystem::isFile(const std::string& path) const {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path.c_str(), &info) && info.type == SDL_PATHTYPE_FILE;
}

bool FileSystem::isFolder(const std::string& path) const {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path.c_str(), &info) && info.type == SDL_PATHTYPE_DIRECTORY;
}

bool FileSystem::isInside(const std::string& path, const std::string& folder) const {
    namespace fs = std::filesystem;
    const auto real = [](const std::string& text) {
        std::error_code error;
        // A relative path that does not exist would stay relative.
        fs::path result = fs::absolute(fs::path(std::u8string(text.begin(), text.end())), error);
        result = error ? fs::path() : fs::weakly_canonical(result, error);
        if (error) {
            return fs::path();
        }
        return result.has_filename() ? result : result.parent_path();
    };
    const fs::path root = real(folder);
    const fs::path target = real(path);
    return !root.empty() && std::ranges::mismatch(root, target).in1 == root.end();
}

std::optional<FileStamp> FileSystem::stamp(const std::string& path) const {
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(path.c_str(), &info) || info.type != SDL_PATHTYPE_FILE) {
        return std::nullopt;
    }
    return FileStamp{info.size, info.modify_time};
}

Result<std::vector<FolderEntry>> FileSystem::list(const std::string& folder) const {
    std::vector<FolderEntry> entries;
    const auto callback = [](void* user, const char* parent, const char* name) -> SDL_EnumerationResult {
        SDL_PathInfo info;
        if (SDL_GetPathInfo((std::string(parent) + name).c_str(), &info)) {
            static_cast<std::vector<FolderEntry>*>(user)->push_back(
                {name, info.type == SDL_PATHTYPE_DIRECTORY, info.size, info.modify_time});
        }
        return SDL_ENUM_CONTINUE;
    };
    if (!SDL_EnumerateDirectory(folder.c_str(), callback, &entries)) {
        return sdlError(ErrorCode::NotFound, "could not list the folder " + folder);
    }
    std::ranges::sort(entries, {}, &FolderEntry::name);
    return entries;
}

Result<void> FileSystem::createFolder(const std::string& path) const {
    if (!SDL_CreateDirectory(path.c_str())) {
        return sdlError(ErrorCode::Io, "could not create the folder " + path);
    }
    return {};
}

Result<void> FileSystem::remove(const std::string& path) const {
    if (!SDL_RemovePath(path.c_str())) {
        Error error = sdlError(ErrorCode::Io, "could not remove " + path);
        // Windows has an error of its own for a missing folder, which SDL does not take for a missing file.
        const auto slash = path.find_last_of('/');
        if (slash != std::string::npos && slash > 0 && !SDL_GetPathInfo(path.substr(0, slash).c_str(), nullptr)) {
            return {};
        }
        return error;
    }
    return {};
}

Result<void> FileSystem::removeAll(const std::string& path) const {
    // A link to a folder goes here, so that the files behind it stay.
    if (SDL_RemovePath(path.c_str()) || !isFolder(path)) {
        return remove(path);
    }
    MUTT_TRY_ASSIGN(const auto entries, list(path));
    for (const FolderEntry& entry : entries) {
        MUTT_TRY(removeAll(joinPath(path, entry.name)));
    }
    return remove(path);
}

Result<void> FileSystem::move(const std::string& from, const std::string& to) const {
    if (!SDL_GetPathInfo(from.c_str(), nullptr)) {
        return Error(ErrorCode::NotFound, "\"" + from + "\" does not exist");
    }
#ifdef _WIN32
    // Upper and lower case are the same here, so a file that only changes these finds itself.
    const bool sameFile = from != to && SDL_strcasecmp(from.c_str(), to.c_str()) == 0;
#else
    constexpr bool sameFile = false;
#endif
    if (!sameFile && SDL_GetPathInfo(to.c_str(), nullptr)) {
        return Error(ErrorCode::AlreadyExists, "\"" + to + "\" exists already");
    }
    if (!SDL_RenamePath(from.c_str(), to.c_str())) {
        return sdlError(ErrorCode::Io, "could not move " + from + " to " + to);
    }
    return {};
}

Result<void> FileSystem::copy(const std::string& from, const std::string& to) const {
    if (SDL_GetPathInfo(to.c_str(), nullptr)) {
        return Error(ErrorCode::AlreadyExists, "\"" + to + "\" exists already");
    }
    if (isFolder(from)) {
        if (to.starts_with(from + "/")) {
            return Error(ErrorCode::InvalidArgument, "a folder cannot be copied into itself");
        }
        MUTT_TRY_ASSIGN(const auto entries, list(from));
        MUTT_TRY(createFolder(to));
        for (const FolderEntry& entry : entries) {
            MUTT_TRY(copy(joinPath(from, entry.name), joinPath(to, entry.name)));
        }
        return {};
    }
    if (!SDL_CopyFile(from.c_str(), to.c_str())) {
        return sdlError(ErrorCode::Io, "could not copy " + from);
    }
    return {};
}

Result<std::string> FileSystem::userDataFolder(const std::string& game) const {
    char* folder = SDL_GetPrefPath(nullptr, game.c_str());
    if (!folder) {
        return sdlError(ErrorCode::Io, "could not find the folder for user data");
    }
    std::string path = withoutTrailingSlash(folder);
    SDL_free(folder);
    return path;
}

std::string FileSystem::programFolder() const {
    const char* folder = SDL_GetBasePath();
    return folder ? withoutTrailingSlash(folder) : ".";
}

}  // namespace mutt::newfoundland
