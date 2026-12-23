#pragma once

#include "mutt/corgi/world.h"
#include "mutt/newfoundland/platform.h"

namespace mutt::greyhound {

struct FrameResult {
    // The game called Game.quit(), or the window was closed.
    bool quit = false;
    int fixedSteps = 0;
};

// Runs the frames of the game, the editor, and the tests. See docs/specs/greyhound.md.
class GameLoop {
public:
    explicit GameLoop(newfoundland::Platform& platform) : platform_(platform) {}

    // The world must have the services of GreyhoundModule. The caller supplies the time, so tests need no real clock.
    FrameResult runFrame(corgi::World& world, double elapsedSeconds);

private:
    newfoundland::Platform& platform_;
};

}  // namespace mutt::greyhound
