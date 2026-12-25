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

private:
    int maxFps_ = 0;
    std::uint64_t next_ = 0;  // when the frame that ends now should have ended
};

}  // namespace mutt::greyhound
