#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "mutt/beagle/profiler.h"

using namespace mutt::beagle;
using Catch::Approx;

namespace mutt::kennel {
struct FetchSystem {};
}  // namespace mutt::kennel

namespace {

struct HiddenSystem {};

// A clock that the test moves, and the profiler that uses it.
struct Clock {
    double time = 100.0;
    Profiler profiler{[this] { return time; }};

    void scope(ProfileKind kind, const char* name, double before, const auto& inside, double after) {
        const ProfileScope measured(kind, [&] { return name; });
        time += before;
        inside();
        time += after;
    }
    void scope(ProfileKind kind, const char* name, double seconds) {
        scope(kind, name, seconds, [] {}, 0.0);
    }
    // An update of 1 + 2 + 3 seconds, in which a script takes 2, and a render phase of 4.
    void frame() {
        profiler.nextFrame();
        const ProfilerScope recording(&profiler);
        scope(ProfileKind::Phase, "Update", 1.0, [&] { scope(ProfileKind::Script, "dog.lua: OnUpdate", 2.0); }, 3.0);
        time += 10.0;  // the work of somebody else
        scope(ProfileKind::Phase, "Render", 4.0);
    }
};

}  // namespace

TEST_CASE("a capture has the asked number of frames, with nested scopes") {
    Clock clock;
    clock.frame();
    CHECK(clock.profiler.capture().frames.empty());

    clock.profiler.start(2);
    CHECK(clock.profiler.isCapturing());
    for (int i = 0; i < 4; ++i) {
        clock.frame();
    }

    CHECK_FALSE(clock.profiler.isCapturing());
    const ProfileCapture& capture = clock.profiler.capture();
    REQUIRE(capture.frames.size() == 2);
    CHECK(capture.frames[1].first == 3);
    CHECK(capture.frames[1].count == 3);
    CHECK(capture.frames[1].duration == Approx(10.0));
    REQUIRE(capture.events.size() == 6);
    CHECK(capture.names[capture.events[1].name].text == "dog.lua: OnUpdate");
    CHECK(capture.names[capture.events[1].name].kind == ProfileKind::Script);
    CHECK(capture.events[1].depth == 1);
    CHECK(capture.events[1].start == Approx(1.0));
    CHECK(capture.events[1].duration == Approx(2.0));
    CHECK(capture.events[2].depth == 0);
}

TEST_CASE("totals add up all frames, and tell the time that a scope itself took") {
    Clock clock;
    clock.profiler.start(3);
    for (int i = 0; i < 4; ++i) {
        clock.frame();
    }

    const auto phases = profileTotals(clock.profiler.capture(), ProfileKind::Phase);
    const auto scripts = profileTotals(clock.profiler.capture(), ProfileKind::Script);

    REQUIRE(phases.size() == 2);
    CHECK(phases[0].name == "Update");
    CHECK(phases[0].calls == 3);
    CHECK(phases[0].seconds == Approx(18.0));
    CHECK(phases[0].ownSeconds == Approx(12.0));
    REQUIRE(scripts.size() == 1);
    CHECK(scripts[0].seconds == Approx(6.0));
}

TEST_CASE("a scope inside another of the same name does not count twice") {
    Clock clock;
    clock.profiler.start(1);
    clock.profiler.nextFrame();
    {
        const ProfilerScope recording(&clock.profiler);
        clock.scope(ProfileKind::Script, "a", 1.0, [&] { clock.scope(ProfileKind::Script, "a", 2.0); }, 0.0);
    }
    clock.profiler.finish();

    const auto totals = profileTotals(clock.profiler.capture(), ProfileKind::Script);

    REQUIRE(totals.size() == 1);
    CHECK(totals[0].calls == 2);
    CHECK(totals[0].seconds == Approx(3.0));
    CHECK(totals[0].ownSeconds == Approx(3.0));
}

TEST_CASE("a capture that ends early keeps its frames, and a new one forgets them") {
    Clock clock;
    clock.profiler.start(100);
    clock.frame();
    clock.frame();
    clock.profiler.finish();
    CHECK_FALSE(clock.profiler.isCapturing());
    CHECK(clock.profiler.capture().frames.size() == 2);

    clock.profiler.start(5);
    CHECK(clock.profiler.capture().events.empty());
}

TEST_CASE("without a capture, the name of a scope is not even made") {
    Clock clock;
    clock.profiler.nextFrame();
    const ProfilerScope recording(&clock.profiler);
    bool made = false;
    {
        const ProfileScope scope(ProfileKind::Other, [&] {
            made = true;
            return "name";
        });
    }
    CHECK_FALSE(made);
}

TEST_CASE("a capture is written in the Chrome trace format") {
    Clock clock;
    clock.profiler.start(1);
    clock.profiler.nextFrame();
    {
        const ProfilerScope recording(&clock.profiler);
        clock.scope(ProfileKind::System, "a \"b\" \\", 0.5);
    }
    clock.profiler.finish();

    const std::string text = chromeTrace(clock.profiler.capture());

    CHECK(text.find(R"({"name":"Frame 1","cat":"frame","ph":"X","pid":1,"tid":1,"ts":0.000,"dur":500000.000})") !=
          std::string::npos);
    CHECK(text.find(R"({"name":"a \"b\" \\","cat":"system","ph":"X","pid":1,"tid":2,"ts":0.000,"dur":500000.000})") !=
          std::string::npos);
    CHECK(text.ends_with("]}\n"));
}

TEST_CASE("the plain name of a class has no namespace") {
    CHECK(plainTypeName(typeid(mutt::kennel::FetchSystem)) == "FetchSystem");
    CHECK(plainTypeName(typeid(HiddenSystem)) == "HiddenSystem");
}

TEST_CASE("the scopes of a frame form a tree, in which repeated ones are together") {
    Clock clock;
    clock.profiler.start(1);
    clock.profiler.nextFrame();
    {
        const ProfilerScope recording(&clock.profiler);
        for (int i = 0; i < 3; ++i) {
            clock.scope(ProfileKind::Phase, "Physics", 1.0, [&] { clock.scope(ProfileKind::System, "Step", 2.0); }, 0.0);
        }
        clock.scope(ProfileKind::Phase, "Update", 1.0);
    }
    clock.profiler.finish();

    const auto tree = profileTree(clock.profiler.capture(), 0);

    REQUIRE(tree.size() == 2);
    CHECK(tree[0].name == "Physics");
    CHECK(tree[0].calls == 3);
    CHECK(tree[0].seconds == Approx(9.0));
    REQUIRE(tree[0].inside.size() == 1);
    CHECK(tree[0].inside[0].calls == 3);
    CHECK(tree[0].inside[0].seconds == Approx(6.0));
    CHECK(tree[1].inside.empty());
    CHECK(profileTree(clock.profiler.capture(), 1).empty());
}
