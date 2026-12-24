#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "mutt/basenji/result.h"
#include "mutt/collie/value.h"
#include "mutt/labrador/asset_index.h"
#include "mutt/labrador/asset_manager.h"
#include "mutt/newfoundland/file_system.h"

// Turns a project into a folder that runs on a clean machine. See docs/specs/bernard.md.

namespace mutt::bernard {

// The "export" section of a project.
struct ExportSettings {
    std::string version = "0.1.0";
    std::string icon;  // empty for the engine's own
    std::string copyright;
    bool includeAll = false;  // instead of only what is used
    std::vector<std::string> alwaysInclude;
    bool archive = true;
    friend bool operator==(const ExportSettings&, const ExportSettings&) = default;
};
Result<ExportSettings> readExportSettings(const collie::Value& section);

// Everything that an export needs to know about a project. Nothing in it refers to the engine, so that the rest can
// happen on another thread.
struct ExportPlan {
    std::string name;
    std::string projectFolder;
    ExportSettings settings;
    std::string projectText;         // project.mutt, without what only matters to the editor
    std::vector<std::string> files;  // such as "sprites/hero.png", sorted
    // The content of those files that the game gets in another form, such as compiled shaders.
    std::map<std::string, std::string> imported{};
    labrador::AssetIndex index;
    std::vector<std::string> warnings{};  // what the developer should change before players get the game
    std::vector<std::string> leftOut;  // paths of assets, such as "res://old.png", sorted
};
// Checks the references of the project's assets and chooses those that the game needs. The assets must have been opened
// with IndexSource::Scan.
Result<ExportPlan> planExport(const labrador::AssetManager& assets);

struct ExportOptions {
    std::string folder;   // where the game will be. Replaced if it is an earlier export
    std::string program;  // a release build of the program that runs the game
    // Called with how much is done, from 0 to 1, and what happens next. Returning false cancels the export.
    std::function<bool(float, std::string_view)> progress{};
};
struct ExportResult {
    std::string program;  // the file that starts the game
    std::uint64_t bytes = 0;
};
// Any thread may call this. After an error, an earlier export is as it was.
Result<ExportResult> runExport(const newfoundland::FileSystem& files, const ExportPlan& plan,
                               const ExportOptions& options);

// The file name of the game's program: "Good Boy.exe" on Windows, and "good-boy" on Linux.
std::string programFileName(std::string_view gameName);

// The release build of a game with C++ code, which mutt_add_game knows. See docs/specs/bernard.md §6.
struct GameProgram {
    std::string path;
    std::vector<std::string> sourceFolders;
    std::string buildCommand;
};
// An error with the command if the program is missing or older than its code.
Result<void> checkProgram(const newfoundland::FileSystem& files, const GameProgram& program);

// The release build of the engine's own program for games, next to this one. NotFound if there is none.
Result<std::string> findProgram(const newfoundland::FileSystem& files, const std::string& programFolder);

}  // namespace mutt::bernard
