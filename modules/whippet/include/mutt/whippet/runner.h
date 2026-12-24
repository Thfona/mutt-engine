#pragma once

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "mutt/basenji/result.h"
#include "mutt/beagle/log.h"
#include "mutt/corgi/module.h"
#include "mutt/corgi/world.h"
#include "mutt/newfoundland/platform.h"

// Runs a game without the editor. See docs/specs/whippet.md.

namespace mutt::whippet {

enum ExitCode : int {
    Success = 0,
    InvalidStart = 1,  // arguments, the project, or a missing asset index
    NoDisplay = 2,     // no usable display or GPU
    NoScene = 3,       // the first scene did not load
    BadAssets = 4,     // --check found an asset that does not load
};

struct Arguments {
    std::string project;
    std::string scene;
    bool headless = false;
    std::optional<int> frames;
    bool buildIndex = false;
    bool check = false;  // load every asset instead of running
    std::string gpu;
    std::optional<beagle::Severity> logLevel;
    struct Profile {
        int frames = 0;
        std::string file;
    };
    std::optional<Profile> profile;
    std::string resourceReport;  // a file
};

// besideGame is true if the program is in the folder of a game. Players cannot load anything else then.
Result<Arguments> parseArguments(const std::vector<std::string>& arguments, bool besideGame);

// What a program with its own C++ code adds. Everything has a default.
struct Host {
    std::vector<std::unique_ptr<corgi::Module>> modules;
    // The folder of the program.
    std::string programFolder;
    // user://
    std::string userFolder;
};

// Pressing F3 shows or hides the outlines of colliders. Release builds cannot show them.
void switchDebugDrawing(corgi::World& world, std::span<const newfoundland::PlatformEvent> events);

// Runs until the game ends, and returns the exit code of the program. The arguments do not include its name.
int runGame(const std::vector<std::string>& arguments, Host host = {});

}  // namespace mutt::whippet
