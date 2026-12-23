#pragma once

#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "mutt/basenji/math.h"
#include "mutt/basenji/string_id.h"

// Collects outlines in world coordinates for one frame. See docs/specs/beagle.md §2.

namespace mutt::beagle {

class DebugDraw {
public:
    struct Line {
        Vec2 from;
        Vec2 to;
        Color color;
    };

    // Channels are off until they are enabled. In release builds they can never be enabled.
    void setEnabled(std::string_view channel, bool enabled);
    bool isEnabled(std::string_view channel) const;

    void line(std::string_view channel, Vec2 from, Vec2 to, Color color);
    void circle(std::string_view channel, Vec2 center, float radius, Color color);
    // Closed: the last point is joined to the first.
    void polygon(std::string_view channel, std::span<const Vec2> points, Color color);

    // Everything is stored as lines, so that a renderer needs only one kind of shape.
    std::span<const Line> lines() const { return lines_; }
    void clear() { lines_.clear(); }

private:
    std::unordered_map<StringId, bool> channels_;
    std::vector<Line> lines_;
};

}  // namespace mutt::beagle
