#include "mutt/beagle/debug_draw.h"

#include <cmath>
#include <numbers>

namespace mutt::beagle {

#if MUTT_DEV

void DebugDraw::setEnabled(std::string_view channel, bool enabled) {
    channels_[StringId(channel)] = enabled;
}

bool DebugDraw::isEnabled(std::string_view channel) const {
    const auto it = channels_.find(StringId(channel));
    return it != channels_.end() && it->second;
}

void DebugDraw::line(std::string_view channel, Vec2 from, Vec2 to, Color color) {
    if (isEnabled(channel)) {
        lines_.push_back({from, to, color});
    }
}

void DebugDraw::circle(std::string_view channel, Vec2 center, float radius, Color color) {
    if (!isEnabled(channel)) {
        return;
    }
    constexpr int segments = 24;
    Vec2 previous = center + Vec2{radius, 0};
    for (int i = 1; i <= segments; ++i) {
        const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / segments;
        const Vec2 next = center + Vec2{std::cos(angle), std::sin(angle)} * radius;
        lines_.push_back({previous, next, color});
        previous = next;
    }
}

void DebugDraw::polygon(std::string_view channel, std::span<const Vec2> points, Color color) {
    if (!isEnabled(channel) || points.size() < 2) {
        return;
    }
    Vec2 previous = points.back();
    for (Vec2 point : points) {
        lines_.push_back({previous, point, color});
        previous = point;
    }
}

void DebugDraw::text(std::string_view channel, Vec2 position, std::string_view text, Color color) {
    if (isEnabled(channel)) {
        labels_.push_back({position, std::string(text), color});
    }
}

#else

void DebugDraw::setEnabled(std::string_view, bool) {}
bool DebugDraw::isEnabled(std::string_view) const { return false; }
void DebugDraw::line(std::string_view, Vec2, Vec2, Color) {}
void DebugDraw::circle(std::string_view, Vec2, float, Color) {}
void DebugDraw::polygon(std::string_view, std::span<const Vec2>, Color) {}
void DebugDraw::text(std::string_view, Vec2, std::string_view, Color) {}

#endif

}  // namespace mutt::beagle
