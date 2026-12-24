#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "mutt/newfoundland/file_system.h"

// Copies of unsaved work, for the case that the editor stops unexpectedly. See docs/specs/shepherd.md §9.2.

namespace mutt::shepherd {

class Document;

struct RecoveryCopy {
    struct File {
        std::string path{};  // empty for a new scene
        std::string text{};
        std::int64_t time = 0;  // seconds since 1970, when this text was first copied
        friend bool operator==(const File&, const File&) = default;
    };
    // The scene that was open, with or without unsaved changes.
    std::string scene{};
    std::vector<File> files{};
};

// All copies of a project are in one file, so that they always belong together. Only the editor that holds the lock of
// the project may use it.
class RecoveryFile {
public:
    RecoveryFile(const newfoundland::FileSystem& files, const std::string& projectFolder);

    // What an editor left that did not close the project. Empty after a normal end. InvalidData if the file is damaged.
    Result<std::optional<RecoveryCopy>> read() const;
    // Copies everything that is not saved. Without such changes, the file is removed.
    Result<void> write(const Document& document, std::int64_t now);
    Result<void> remove();
    // For copies that could not be opened, so that the next one does not replace them. Returns the new path.
    Result<std::string> setAside();

private:
    const newfoundland::FileSystem& files_;
    std::string folder_;
    std::vector<RecoveryCopy::File> last_;
};

}  // namespace mutt::shepherd
