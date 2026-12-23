#include "physics_debug_draw.h"

#include <algorithm>
#include <cmath>

#include "simulation.h"

namespace mutt::boxer {
namespace {

constexpr Color staticColor{0.5f, 0.9f, 0.5f, 1.0f};
constexpr Color kinematicColor{0.5f, 0.5f, 1.0f, 1.0f};
constexpr Color dynamicColor{1.0f, 0.7f, 0.6f, 1.0f};
constexpr Color characterColor{0.4f, 0.9f, 1.0f, 1.0f};
constexpr Color triggerColor{1.0f, 0.5f, 1.0f, 1.0f};

void drawShape(beagle::DebugDraw& draw, const ColliderShape& shape, const Affine2& matrix, Color color) {
    std::vector<Vec2> points;
    for (const Vec2 point : shape.points) {
        points.push_back(matrix.transformPoint(point));
    }
    const float radius = shape.radius * std::max(length(matrix.xAxis), length(matrix.yAxis));
    switch (shape.kind) {
        case ColliderShape::Kind::Circle: draw.circle("physics", points[0], radius, color); break;
        case ColliderShape::Kind::Capsule: {
            const Vec2 along = normalized(points[1] - points[0]);
            const float start = std::atan2(along.x, -along.y);  // of the side to the right of the direction
            constexpr int steps = 12;
            std::vector<Vec2> outline;
            for (int end = 0; end < 2; ++end) {
                for (int i = 0; i <= steps; ++i) {
                    const float angle = start + std::numbers::pi_v<float> *
                                                    (static_cast<float>(end) + static_cast<float>(i) / steps - 1.0f);
                    outline.push_back(points[static_cast<std::size_t>(end)] +
                                      Vec2{std::cos(angle), std::sin(angle)} * radius);
                }
            }
            draw.polygon("physics", outline, color);
            break;
        }
        case ColliderShape::Kind::Polygon:
        case ColliderShape::Kind::Chain: draw.polygon("physics", points, color); break;
    }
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

void PhysicsDebugDraw::run(corgi::World& world, const corgi::FrameTime& time) {
    beagle::DebugDraw& draw = world.debugDraw();
    if (!draw.isEnabled("physics")) {
        return;
    }
    world.each<Collider>([&](Collider& collider) {
        const Color color = colorOf(collider);
        const Affine2 matrix = collider.transform().renderMatrix(time.alpha);
        for (const ColliderShape& shape : collider.shapes()) {
            drawShape(draw, shape, matrix, color);
        }
    });
    world.each<CharacterController>([&](CharacterController& controller) {
        const Vec2 scale = controller.transform().worldScale();
        const Vec2 position = controller.transform().renderMatrix(time.alpha).translation;
        drawShape(draw, controller.shape(),
                  Affine2::fromTransform(position, 0.0f, {std::abs(scale.x), std::abs(scale.y)}), characterColor);
    });
    if (!world.isEditMode()) {
        world.service<PhysicsService>()->simulation().drawDebug(draw);
    }
}

}  // namespace mutt::boxer
