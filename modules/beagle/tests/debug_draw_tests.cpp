#include <catch2/catch_test_macros.hpp>

#include "mutt/beagle/debug_draw.h"

using namespace mutt;

TEST_CASE("shapes are collected only for enabled channels") {
    beagle::DebugDraw draw;
    draw.line("physics", {0, 0}, {1, 1}, Color::white());
    CHECK(draw.lines().empty());

    draw.setEnabled("physics", true);
    draw.line("physics", {0, 0}, {1, 1}, Color::white());
    const Vec2 triangle[] = {{0, 0}, {1, 0}, {0, 1}};
    draw.polygon("physics", triangle, Color::white());
    draw.line("other", {0, 0}, {1, 1}, Color::white());
    draw.text("physics", {0, 0}, "speed 3", Color::white());
    draw.text("other", {0, 0}, "hidden", Color::white());

    CHECK(draw.isEnabled("physics") == static_cast<bool>(MUTT_DEV));
    CHECK(draw.lines().size() == (MUTT_DEV ? 4u : 0u));
    CHECK(draw.labels().size() == (MUTT_DEV ? 1u : 0u));
    draw.clear();
    CHECK(draw.lines().empty());
    CHECK(draw.labels().empty());
}
