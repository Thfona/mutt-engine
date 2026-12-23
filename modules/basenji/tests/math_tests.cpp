#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "mutt/basenji/math.h"

using namespace mutt;
using Catch::Approx;

namespace {
void checkNear(Vec2 actual, Vec2 expected) {
    CHECK(actual.x == Approx(expected.x).margin(1e-5));
    CHECK(actual.y == Approx(expected.y).margin(1e-5));
}
}  // namespace

TEST_CASE("a matrix scales, then rotates counterclockwise, then moves") {
    const auto matrix = Affine2::fromTransform({10, 5}, toRadians(90), {2, 3});
    checkNear(matrix.transformPoint({1, 0}), {10, 7});
    checkNear(matrix.transformPoint({0, 1}), {7, 5});
    checkNear(matrix.transformVector({1, 0}), {0, 2});
}

TEST_CASE("multiplied matrices apply the right one first") {
    const auto parent = Affine2::fromTransform({1, 0}, toRadians(90), {1, 1});
    const auto child = Affine2::fromTransform({2, 0}, 0, {1, 1});
    checkNear((parent * child).transformPoint({0, 0}), {1, 2});
}

TEST_CASE("an inverse undoes its matrix, and a flat matrix has none") {
    const auto matrix = Affine2::fromTransform({3, -4}, toRadians(33), {2, -0.5f});
    const auto inverse = matrix.inverse();
    REQUIRE(inverse);
    checkNear(inverse->transformPoint(matrix.transformPoint({7, 9})), {7, 9});
    CHECK_FALSE(Affine2::fromTransform({}, 0, {0, 1}).inverse());
}

TEST_CASE("decomposing returns the original parts") {
    const auto parts = decompose(Affine2::fromTransform({3, -4}, toRadians(33), {2, 0.5f}));
    checkNear(parts.position, {3, -4});
    CHECK(toDegrees(parts.radians) == Approx(33));
    checkNear(parts.scale, {2, 0.5f});
    CHECK(parts.skew == Approx(0).margin(1e-6));
}

TEST_CASE("a mirrored matrix decomposes to parts that rebuild it") {
    const auto matrix = Affine2::fromTransform({1, 2}, toRadians(20), {-2, 3});
    const auto parts = decompose(matrix);
    const auto rebuilt = Affine2::fromTransform(parts.position, parts.radians, parts.scale);
    checkNear(rebuilt.xAxis, matrix.xAxis);
    checkNear(rebuilt.yAxis, matrix.yAxis);
}

TEST_CASE("a skewed matrix is reported as skewed") {
    const auto matrix = Affine2::fromTransform({}, 0, {2, 1}) * Affine2::fromTransform({}, toRadians(45), {1, 1});
    CHECK(std::abs(decompose(matrix).skew) > 0.1f);
}

TEST_CASE("angles blend along the shorter way around") {
    CHECK(toDegrees(lerpAngle(toRadians(170), toRadians(-170), 0.5f)) == Approx(180));
    CHECK(toDegrees(lerpAngle(toRadians(10), toRadians(30), 0.25f)) == Approx(15));
}

TEST_CASE("the zero vector normalizes to zero") {
    CHECK(normalized({0, 0}) == Vec2{0, 0});
    CHECK(length(normalized({3, 4})) == Approx(1));
}

TEST_CASE("colours are read from and written to hex text") {
    CHECK(Color::parse("#FF000080")->toString() == "#FF000080");
    CHECK(Color::parse("#ff0000")->toString() == "#FF0000FF");
    CHECK_FALSE(Color::parse("FF0000FF"));
    CHECK_FALSE(Color::parse("#FF00"));
    CHECK_FALSE(Color::parse("#GG0000FF"));
    CHECK((Color{1, 0, 0, 1}).toRgba8() == 0xFF0000FFu);
    for (int i = 0; i < 256; ++i) {
        const float channel = static_cast<float>(i) / 255.0f;
        const std::string text = Color{channel, channel, channel, channel}.toString();
        REQUIRE(Color::parse(text)->toString() == text);
    }
}

TEST_CASE("transformed bounds enclose the rotated rectangle") {
    const auto bounds = Affine2::fromTransform({10, 0}, toRadians(90), {1, 1}).transformBounds({0, 0, 4, 2});
    checkNear(bounds.min(), {8, 0});
    checkNear(bounds.max(), {10, 4});
}
