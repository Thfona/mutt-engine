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
    FrameResult runFrame(corgi::World& world, double elapsedSeconds) {
        const FrameResult result = update(world, elapsedSeconds);
        draw(world);
        return result;
    }
    // The two halves of a frame, for the editor, which builds its panels between them.
    FrameResult update(corgi::World& world, double elapsedSeconds);
    void draw(corgi::World& world);

    // --- For the editor's pause button ---

    // Nothing but drawing happens until resume, not even input or objects that run while the game is paused. The time
    // until then is not made up for.
    void suspend() { suspended_ = true; }
    void resume() { suspended_ = false; }
    bool isSuspended() const { return suspended_; }
    // While suspended, the next frame runs one fixed step and one update of the same length.
    void step() { stepRequested_ = suspended_; }

private:
    newfoundland::Platform& platform_;
    bool suspended_ = false;
    bool stepRequested_ = false;
};

}  // namespace mutt::greyhound
