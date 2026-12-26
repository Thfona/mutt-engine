#include "mutt/greyhound/frame_limiter.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <memory>

using namespace mutt;
using namespace mutt::greyhound;

namespace {

constexpr std::uint64_t millisecond = 1'000'000;

struct Loop {
    std::unique_ptr<newfoundland::NullPlatform> platform = newfoundland::createNullPlatform();
    FrameLimiter limiter;

    // Returns how long the frame took with its wait, in milliseconds.
    double frame(int maxFps, std::uint64_t work) {
        const std::uint64_t start = platform->ticksNs();
        platform->advance(work);
        limiter.wait(*platform, maxFps);
        return static_cast<double>(platform->ticksNs() - start) / static_cast<double>(millisecond);
    }
};

}  // namespace

TEST_CASE("frames that differ in their work start at the pace of the limit") {
    Loop loop;
    loop.frame(100, 0);
    for (int i = 0; i < 50; ++i) {
        CHECK(loop.frame(100, static_cast<std::uint64_t>(i % 9) * millisecond) == Catch::Approx(10));
    }
}

TEST_CASE("frames do not wait without a limit, or when they take longer than it allows") {
    Loop loop;
    CHECK(loop.frame(0, millisecond) == Catch::Approx(1));
    loop.frame(100, 0);
    for (int i = 0; i < 20; ++i) {
        CHECK(loop.frame(100, 15 * millisecond) == Catch::Approx(15));
    }
    CHECK(loop.frame(0, millisecond) == Catch::Approx(1));
}

TEST_CASE("the frames after a long one do not hurry to catch up") {
    Loop loop;
    loop.frame(100, 0);
    loop.frame(100, 500 * millisecond);
    for (int i = 0; i < 5; ++i) {
        CHECK(loop.frame(100, millisecond) == Catch::Approx(10));
    }
}

TEST_CASE("a new limit counts from the next frame") {
    Loop loop;
    loop.frame(10, 0);
    loop.frame(10, 0);
    CHECK(loop.frame(200, millisecond) == Catch::Approx(6));
    CHECK(loop.frame(200, millisecond) == Catch::Approx(5));
}

TEST_CASE("frames that end a little late do not lower the frame rate") {
    // As with a display that shows a frame every 7 ms.
    Loop loop;
    loop.frame(100, 0);
    const std::uint64_t start = loop.platform->ticksNs();
    for (int i = 0; i < 700; ++i) {
        loop.frame(100, 0);
        loop.platform->advance((7 * millisecond - loop.platform->ticksNs() % (7 * millisecond)) % (7 * millisecond));
    }
    CHECK(static_cast<double>(loop.platform->ticksNs() - start) / static_cast<double>(millisecond) ==
          Catch::Approx(7000).margin(10));
}

TEST_CASE("a display that does not make frames wait is replaced only after some short frames") {
    Loop loop;
    const auto frame = [&](std::uint64_t used) {
        const std::uint64_t start = loop.platform->ticksNs();
        loop.platform->advance(used);
        loop.limiter.waitWithoutDisplay(*loop.platform, used);
        return static_cast<double>(loop.platform->ticksNs() - start) / static_cast<double>(millisecond);
    };
    // At 240 Hz, drawing gets ahead of the display now and then.
    for (int i = 0; i < 100; ++i) {
        CHECK(frame(i % 10 == 9 ? 4 * millisecond : millisecond / 2) < 5);
    }
    // The display is off.
    for (int i = 0; i < 10; ++i) {
        frame(millisecond / 2);
    }
    CHECK(frame(millisecond / 2) == Catch::Approx(5.5));
    CHECK(frame(millisecond / 2) == Catch::Approx(5.5));
    CHECK(frame(4 * millisecond) == Catch::Approx(4));
    CHECK(frame(millisecond / 2) == Catch::Approx(0.5));
}
