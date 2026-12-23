#pragma once

#include <string>
#include <vector>

#include "mutt/newfoundland/file_system.h"

// What a user sets for all projects, in the user's data folder. See docs/specs/shepherd.md §4.5.

namespace mutt::shepherd {

struct Preferences {
    // Opens a script, such as code -g {file}:{line}. Without one, the system chooses a program.
    std::string scriptCommand{};
    // Seconds after which a script is stopped. 0 turns this off.
    float scriptTimeLimit = 5.0f;
    // Seconds between two copies of unsaved work. 0 turns them off.
    float recoveryInterval = 60.0f;
    friend bool operator==(const Preferences&, const Preferences&) = default;
};
// The defaults if there are none, or for entries that make no sense.
Preferences loadPreferences(const newfoundland::FileSystem& files, const std::string& userFolder);
Result<void> savePreferences(const newfoundland::FileSystem& files, const std::string& userFolder,
                             const Preferences& preferences);

// The program and its arguments. Spaces separate them, except between quotation marks. {file} and {line} are replaced
// afterwards, so that a file name can contain anything. Without {file}, it is added at the end. Empty for an empty
// command.
std::vector<std::string> commandFor(const std::string& command, const std::string& file, int line);

}  // namespace mutt::shepherd
