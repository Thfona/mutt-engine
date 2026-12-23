#include "mutt/newfoundland/file_system.h"

#ifdef _WIN32
#include <Windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

#include <cerrno>
#endif

#include <system_error>

namespace mutt::newfoundland {

#ifdef _WIN32

FileLock::~FileLock() { CloseHandle(static_cast<HANDLE>(reinterpret_cast<void*>(file_))); }

Result<std::unique_ptr<FileLock>> FileSystem::lock(const std::string& path) const {
    const int length = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    std::wstring name(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, name.data(), length);
    // Nobody else can open the file until this handle is closed, which also happens if the process stops.
    const HANDLE file = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        const DWORD code = GetLastError();
        if (code == ERROR_SHARING_VIOLATION) {
            return Error(ErrorCode::Unavailable, path + " is locked by another program");
        }
        return Error(ErrorCode::Io, "could not lock " + path + ": " + std::system_category().message(static_cast<int>(code)));
    }
    return std::unique_ptr<FileLock>(new FileLock(reinterpret_cast<std::intptr_t>(file)));
}

#else

FileLock::~FileLock() { close(static_cast<int>(file_)); }

Result<std::unique_ptr<FileLock>> FileSystem::lock(const std::string& path) const {
    const int file = open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (file < 0) {
        return Error(ErrorCode::Io, "could not lock " + path + ": " + std::generic_category().message(errno));
    }
    // The system releases it if the process stops.
    if (flock(file, LOCK_EX | LOCK_NB) != 0) {
        const int code = errno;
        close(file);
        if (code == EWOULDBLOCK) {
            return Error(ErrorCode::Unavailable, path + " is locked by another program");
        }
        return Error(ErrorCode::Io, "could not lock " + path + ": " + std::generic_category().message(code));
    }
    return std::unique_ptr<FileLock>(new FileLock(file));
}

#endif

}  // namespace mutt::newfoundland
