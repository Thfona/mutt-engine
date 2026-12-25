#include "mutt/greyhound/frame_limiter.h"

namespace mutt::greyhound {

void FrameLimiter::wait(newfoundland::Platform& platform, int maxFps) {
    if (maxFps <= 0) {
        maxFps_ = 0;
        return;
    }
    const std::uint64_t length = 1'000'000'000 / static_cast<std::uint64_t>(maxFps);
    const std::uint64_t now = platform.ticksNs();
    if (maxFps != maxFps_) {
        maxFps_ = maxFps;
        next_ = now;
    }
    // Counted from the last planned time and not from now, so that waking up late does not add up. A display that shows
    // frames at its own times then still gets the right number of them.
    next_ += length;
    if (next_ + length < now) {
        next_ = now;  // after a long frame, the others do not hurry to catch up
    }
    if (now < next_) {
        platform.waitUntil(next_);
    }
}

}  // namespace mutt::greyhound
