#pragma once

#include <optional>
#include <string>
#include <vector>

#include "mutt/basenji/math.h"
#include "mutt/corgi/component.h"

// What a map of another program says about a place. See docs/specs/dachshund.md §5.7.

namespace mutt::dachshund {

// A value with a name. Only the field that fits its kind is set. None of them is for a reference to nothing.
struct MapProperty {
    std::string name{};
    std::optional<std::string> text{};
    std::optional<double> number{};
    std::optional<bool> flag{};
    std::optional<Color> color{};
    Handle<corgi::GameObject> object{};
};

// Data for scripts. The position of the object is the middle of its area, or the first point if it has no size.
class MapObject final : public corgi::Component {
public:
    std::string kind;
    // In world units, without the scale of the object.
    Vec2 size;
    // The corners of a line or a polygon, in the space of the object.
    std::vector<Vec2> points;
    // Whether the last point is joined to the first.
    bool closed = false;
    std::vector<MapProperty> properties;

    // Null if there is no such property. A whole number is an integer.
    collie::Var get(const std::string& name) const;

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::None; }
};

}  // namespace mutt::dachshund
