#pragma once

#include <cstdint>

#include "mutt/newfoundland/platform.h"

// See docs/specs/greyhound.md §5.4.

namespace mutt::greyhound {

// Keeps a program from drawing more frames than it should.
class FrameLimiter {
public:
    // At the end of each frame. Returns when the next one may start, at once without a limit, which is 0.
    void wait(newfoundland::Platform& platform, int maxFps);

    // At the end of each frame with vertical sync, with the time that it took. Waits a little if the display has not made
    // the last frames wait, for example because it is off, so that they do not use all of the computer.
    void waitWithoutDisplay(newfoundland::Platform& platform, std::uint64_t used);

private:
    int maxFps_ = 0;
    int shortFrames_ = 0;  // one after another
    std::uint64_t next_ = 0;  // when the frame that ends now should have ended
};

}  // namespace mutt::greyhound
