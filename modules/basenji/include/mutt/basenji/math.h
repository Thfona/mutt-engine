#pragma once

#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>

// 2D math. Functions here take radians. Everything a game sees uses degrees (docs/specs/mutt.md §5.1).

namespace mutt::basenji {

constexpr float toRadians(float degrees) { return degrees * (std::numbers::pi_v<float> / 180.0f); }
constexpr float toDegrees(float radians) { return radians * (180.0f / std::numbers::pi_v<float>); }

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;

    constexpr Vec2 operator-() const { return {-x, -y}; }
    constexpr Vec2& operator+=(Vec2 v) { return *this = {x + v.x, y + v.y}; }
    constexpr Vec2& operator-=(Vec2 v) { return *this = {x - v.x, y - v.y}; }
    constexpr Vec2& operator*=(float s) { return *this = {x * s, y * s}; }

    friend constexpr Vec2 operator+(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }
    friend constexpr Vec2 operator-(Vec2 a, Vec2 b) { return {a.x - b.x, a.y - b.y}; }
    friend constexpr Vec2 operator*(Vec2 v, float s) { return {v.x * s, v.y * s}; }
    friend constexpr Vec2 operator*(float s, Vec2 v) { return {v.x * s, v.y * s}; }
    friend constexpr Vec2 operator/(Vec2 v, float s) { return {v.x / s, v.y / s}; }
    friend constexpr bool operator==(Vec2, Vec2) = default;
};

constexpr float dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
constexpr float cross(Vec2 a, Vec2 b) { return a.x * b.y - a.y * b.x; }
constexpr float lengthSquared(Vec2 v) { return dot(v, v); }
inline float length(Vec2 v) { return std::hypot(v.x, v.y); }
inline float distance(Vec2 a, Vec2 b) { return length(a - b); }
// The zero vector normalizes to zero.
Vec2 normalized(Vec2 v);
Vec2 rotated(Vec2 v, float radians);
constexpr Vec2 lerp(Vec2 a, Vec2 b, float t) { return a + (b - a) * t; }
constexpr float lerp(float a, float b, float t) { return a + (b - a) * t; }
// Blends angles along the shorter way around.
float lerpAngle(float a, float b, float t);

// An area with its origin at the smallest x and y. What "smallest y" means depends on the space it is used in.
struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;

    constexpr Vec2 min() const { return {x, y}; }
    constexpr Vec2 max() const { return {x + width, y + height}; }
    constexpr Vec2 size() const { return {width, height}; }
    constexpr Vec2 center() const { return {x + width * 0.5f, y + height * 0.5f}; }
    // The left and lower edges are inside, and the right and upper edges are not.
    constexpr bool contains(Vec2 p) const { return p.x >= x && p.y >= y && p.x < x + width && p.y < y + height; }
    constexpr bool overlaps(const Rect& other) const {
        return x < other.x + other.width && other.x < x + width && y < other.y + other.height &&
               other.y < y + height;
    }
    friend constexpr bool operator==(const Rect&, const Rect&) = default;
};

// sRGB with straight alpha, from 0 to 1.
struct Color {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;

    static constexpr Color white() { return {1, 1, 1, 1}; }
    static constexpr Color black() { return {0, 0, 0, 1}; }

    // Accepts #RRGGBB and #RRGGBBAA, in upper or lower case.
    static std::optional<Color> parse(std::string_view text);
    // Always #RRGGBBAA in upper case, with each channel rounded to 8 bits.
    std::string toString() const;
    // Red in the lowest byte.
    std::uint32_t toRgba8() const;

    friend constexpr bool operator==(const Color&, const Color&) = default;
};

// A 2x3 matrix: a point p becomes xAxis * p.x + yAxis * p.y + translation.
struct Affine2 {
    Vec2 xAxis{1.0f, 0.0f};
    Vec2 yAxis{0.0f, 1.0f};
    Vec2 translation{};

    static Affine2 fromTransform(Vec2 position, float radians, Vec2 scale);

    constexpr Vec2 transformPoint(Vec2 p) const { return xAxis * p.x + yAxis * p.y + translation; }
    constexpr Vec2 transformVector(Vec2 v) const { return xAxis * v.x + yAxis * v.y; }
    constexpr float determinant() const { return cross(xAxis, yAxis); }
    // Empty if the matrix flattens space, for example because a scale is zero.
    std::optional<Affine2> inverse() const;

    // The box around a transformed rectangle.
    Rect transformBounds(const Rect& rect) const;

    // The transform with b applied first, then a.
    friend constexpr Affine2 operator*(const Affine2& a, const Affine2& b) {
        return {a.transformVector(b.xAxis), a.transformVector(b.yAxis), a.transformPoint(b.translation)};
    }
    friend constexpr bool operator==(const Affine2&, const Affine2&) = default;
};

struct Decomposed {
    Vec2 position;
    float radians = 0.0f;
    Vec2 scale{1.0f, 1.0f};
    // Cosine of the angle between the axes. It is not zero if the matrix is skewed, and then the rest is approximate.
    float skew = 0.0f;
};

// A mirrored matrix is reported with a negative Y scale.
Decomposed decompose(const Affine2& matrix);

}  // namespace mutt::basenji

namespace mutt {
using namespace basenji;
}
