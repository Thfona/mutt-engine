#include "mutt/boxer/collider.h"

#include <algorithm>
#include <cmath>

namespace mutt::boxer {
namespace {

// Box2D joins points that are closer than this.
constexpr float smallestDistance = 0.005f;

float signedArea(const std::vector<Vec2>& points) {
    float area = 0.0f;
    for (std::size_t i = 0; i < points.size(); ++i) {
        area += cross(points[i], points[(i + 1) % points.size()]) * 0.5f;
    }
    return area;
}

}  // namespace

bool isConvex(const std::vector<Vec2>& points) {
    const std::size_t count = points.size();
    if (count < 3 || count > 8) {
        return false;
    }
    const float direction = signedArea(points) < 0 ? -1.0f : 1.0f;
    float turned = 0.0f;
    for (std::size_t i = 0; i < count; ++i) {
        const Vec2 a = points[(i + 1) % count] - points[i];
        const Vec2 b = points[(i + 2) % count] - points[(i + 1) % count];
        // Written this way, NaN is refused as well.
        if (!(length(a) >= smallestDistance && length(a) < 1e5f) || !(cross(a, b) * direction > 0.0f)) {
            return false;
        }
        turned += std::atan2(cross(a, b), dot(a, b)) * direction;
    }
    // A star turns the same way at every corner, but goes around more than once.
    return turned < 7.0f;
}

std::vector<ColliderShape> BoxCollider::shapes() const {
    const Vec2 half = size_ * 0.5f;
    const Vec2 center = offset();
    return {{.kind = ColliderShape::Kind::Polygon,
             .points = {center + Vec2{-half.x, -half.y}, center + Vec2{half.x, -half.y}, center + Vec2{half.x, half.y},
                        center + Vec2{-half.x, half.y}},
             .oneWay = oneWay_}};
}

std::vector<ColliderShape> CircleCollider::shapes() const {
    return {{.kind = ColliderShape::Kind::Circle, .points = {offset()}, .radius = radius_}};
}

std::vector<ColliderShape> CapsuleCollider::shapes() const {
    const bool vertical = size_.y > size_.x;
    const float radius = std::min(size_.x, size_.y) * 0.5f;
    const float middle = std::max(size_.x, size_.y) * 0.5f - radius;
    const Vec2 end = vertical ? Vec2{0, middle} : Vec2{middle, 0};
    return {{.kind = ColliderShape::Kind::Capsule, .points = {offset() - end, offset() + end}, .radius = radius}};
}

Result<void> PolygonCollider::setPoints(std::vector<Vec2> points) {
    if (!isConvex(points)) {
        return Error(ErrorCode::InvalidArgument, "a polygon needs 3 to 8 points that form a convex shape");
    }
    if (signedArea(points) < 0) {
        std::ranges::reverse(points);
    }
    points_ = std::move(points);
    shapesChanged();
    return {};
}

std::vector<ColliderShape> PolygonCollider::shapes() const {
    ColliderShape shape{.kind = ColliderShape::Kind::Polygon, .points = points_, .oneWay = oneWay_};
    for (Vec2& point : shape.points) {
        point += offset();
    }
    return {std::move(shape)};
}

}  // namespace mutt::boxer
