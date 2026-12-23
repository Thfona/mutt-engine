#include "physics_debug_draw.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

#include "mutt/boxer/outlines.h"
#include "simulation.h"

namespace mutt::boxer {
namespace {

constexpr Color staticColor{0.5f, 0.9f, 0.5f, 1.0f};
constexpr Color kinematicColor{0.5f, 0.5f, 1.0f, 1.0f};
constexpr Color dynamicColor{1.0f, 0.7f, 0.6f, 1.0f};
constexpr Color characterColor{0.4f, 0.9f, 1.0f, 1.0f};
constexpr Color triggerColor{1.0f, 0.5f, 1.0f, 1.0f};

using Lines = std::vector<beagle::DebugDraw::Line>;

// Closed: the last point is joined to the first.
void addPolygon(Lines& lines, const std::vector<Vec2>& points, Color color) {
    for (std::size_t i = 0; i < points.size(); ++i) {
        lines.push_back({points[i], points[(i + 1) % points.size()], color});
    }
}

void addArc(std::vector<Vec2>& points, Vec2 center, float radius, float start, float angle, int steps) {
    for (int i = 0; i <= steps; ++i) {
        const float at = start + angle * static_cast<float>(i) / static_cast<float>(steps);
        points.push_back(center + Vec2{std::cos(at), std::sin(at)} * radius);
    }
}

void addShape(Lines& lines, const ColliderShape& shape, const Affine2& matrix, Color color) {
    constexpr float pi = std::numbers::pi_v<float>;
    std::vector<Vec2> points;
    for (const Vec2 point : shape.points) {
        points.push_back(matrix.transformPoint(point));
    }
    const float radius = shape.radius * std::max(length(matrix.xAxis), length(matrix.yAxis));
    std::vector<Vec2> outline;
    switch (shape.kind) {
        case ColliderShape::Kind::Circle:
            addArc(outline, points[0], radius, 0.0f, 2.0f * pi, 24);
            outline.pop_back();  // the same as the first
            break;
        case ColliderShape::Kind::Capsule: {
            const Vec2 along = normalized(points[1] - points[0]);
            const float start = std::atan2(along.x, -along.y);  // of the side to the right of the direction
            addArc(outline, points[0], radius, start - pi, pi, 12);
            addArc(outline, points[1], radius, start, pi, 12);
            break;
        }
        case ColliderShape::Kind::Polygon:
        case ColliderShape::Kind::Chain: outline = std::move(points); break;
        case ColliderShape::Kind::OpenChain:
            for (std::size_t i = 1; i + 2 < points.size(); ++i) {
                lines.push_back({points[i], points[i + 1], color});
            }
            return;
    }
    addPolygon(lines, outline, color);
}

Color colorOf(const Collider& collider) {
    if (collider.isTrigger()) {
        return triggerColor;
    }
    for (const corgi::GameObject* object = &collider.gameObject(); object; object = object->parent()) {
        if (const auto* controller = object->getComponent<CharacterController>(); controller && controller->isActive()) {
            return characterColor;
        }
        if (const auto* rigidbody = object->getComponent<Rigidbody>(); rigidbody && rigidbody->isActive()) {
            switch (rigidbody->bodyType()) {
                case BodyType::Dynamic: return dynamicColor;
                case BodyType::Kinematic: return kinematicColor;
                case BodyType::Static: return staticColor;
            }
        }
    }
    return staticColor;
}

}  // namespace

std::vector<beagle::DebugDraw::Line> colliderOutlines(corgi::World& world, float alpha) {
    Lines lines;
    world.each<Collider>([&](Collider& collider) {
        const Color color = colorOf(collider);
        const Affine2 matrix = collider.transform().renderMatrix(alpha);
        for (const ColliderShape& shape : collider.shapes()) {
            addShape(lines, shape, matrix, color);
        }
    });
    world.each<CharacterController>([&](CharacterController& controller) {
        const Vec2 scale = controller.transform().worldScale();
        const Vec2 position = controller.transform().renderMatrix(alpha).translation;
        addShape(lines, controller.shape(),
                 Affine2::fromTransform(position, 0.0f, {std::abs(scale.x), std::abs(scale.y)}), characterColor);
    });
    return lines;
}

void PhysicsDebugDraw::run(corgi::World& world, const corgi::FrameTime& time) {
    beagle::DebugDraw& draw = world.debugDraw();
    if (!draw.isEnabled("physics")) {
        return;
    }
    for (const auto& line : colliderOutlines(world, time.alpha)) {
        draw.line("physics", line.from, line.to, line.color);
    }
    if (!world.isEditMode()) {
        world.service<PhysicsService>()->simulation().drawDebug(draw);
    }
}

}  // namespace mutt::boxer
