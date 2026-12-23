#include "mutt/basenji/math.h"

#include <algorithm>

namespace mutt::basenji {
namespace {

std::uint32_t toByte(float channel) {
    // The comparison is written so that NaN becomes 0.
    if (!(channel > 0.0f)) {
        return 0;
    }
    return static_cast<std::uint32_t>(std::min(channel, 1.0f) * 255.0f + 0.5f);
}

int hexDigit(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

}  // namespace

Vec2 normalized(Vec2 v) {
    const float size = length(v);
    return size > 0.0f ? v / size : Vec2{};
}

Vec2 rotated(Vec2 v, float radians) {
    const float c = std::cos(radians);
    const float s = std::sin(radians);
    return {v.x * c - v.y * s, v.x * s + v.y * c};
}

float lerpAngle(float a, float b, float t) {
    const float turn = std::remainder(b - a, 2.0f * std::numbers::pi_v<float>);
    return a + turn * t;
}

std::optional<Color> Color::parse(std::string_view text) {
    if ((text.size() != 7 && text.size() != 9) || text[0] != '#') {
        return std::nullopt;
    }
    float channels[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    for (std::size_t i = 0; i < (text.size() - 1) / 2; ++i) {
        const int high = hexDigit(text[1 + i * 2]);
        const int low = hexDigit(text[2 + i * 2]);
        if (high < 0 || low < 0) {
            return std::nullopt;
        }
        channels[i] = static_cast<float>(high * 16 + low) / 255.0f;
    }
    return Color{channels[0], channels[1], channels[2], channels[3]};
}

std::string Color::toString() const {
    constexpr char digits[] = "0123456789ABCDEF";
    std::string text = "#";
    for (float channel : {r, g, b, a}) {
        const std::uint32_t byte = toByte(channel);
        text.push_back(digits[byte >> 4]);
        text.push_back(digits[byte & 0xF]);
    }
    return text;
}

std::uint32_t Color::toRgba8() const {
    return toByte(r) | (toByte(g) << 8) | (toByte(b) << 16) | (toByte(a) << 24);
}

Affine2 Affine2::fromTransform(Vec2 position, float radians, Vec2 scale) {
    const float c = std::cos(radians);
    const float s = std::sin(radians);
    return {{c * scale.x, s * scale.x}, {-s * scale.y, c * scale.y}, position};
}

std::optional<Affine2> Affine2::inverse() const {
    const float det = determinant();
    if (det == 0.0f || !std::isfinite(1.0f / det)) {
        return std::nullopt;
    }
    const float inv = 1.0f / det;
    Affine2 result{{yAxis.y * inv, -xAxis.y * inv}, {-yAxis.x * inv, xAxis.x * inv}, {}};
    result.translation = -result.transformVector(translation);
    return result;
}

Rect Affine2::transformBounds(const Rect& rect) const {
    const Vec2 center = transformPoint(rect.center());
    const Vec2 halfX = xAxis * (rect.width * 0.5f);
    const Vec2 halfY = yAxis * (rect.height * 0.5f);
    const Vec2 half{std::abs(halfX.x) + std::abs(halfY.x), std::abs(halfX.y) + std::abs(halfY.y)};
    return {center.x - half.x, center.y - half.y, half.x * 2.0f, half.y * 2.0f};
}

Decomposed decompose(const Affine2& matrix) {
    Decomposed result;
    result.position = matrix.translation;
    const float sx = length(matrix.xAxis);
    const float sy = length(matrix.yAxis);
    const float sign = matrix.determinant() < 0.0f ? -1.0f : 1.0f;
    result.scale = {sx, sy * sign};
    if (sx > 0.0f) {
        result.radians = std::atan2(matrix.xAxis.y, matrix.xAxis.x);
    } else if (sy > 0.0f) {
        result.radians = std::atan2(-matrix.yAxis.x, matrix.yAxis.y);
    }
    if (sx > 0.0f && sy > 0.0f) {
        result.skew = dot(matrix.xAxis, matrix.yAxis) / (sx * sy);
    }
    return result;
}

}  // namespace mutt::basenji
