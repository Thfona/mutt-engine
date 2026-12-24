#include "mutt/boxer/ground.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "simulation.h"

namespace mutt::boxer {
namespace {

using corgi::GameObject;
using detail::fromBox;
using detail::toBox;

// Something may be this far inside the ground and still count as standing on it. Things beside each other must overlap
// by more than this to land on each other, so an object fits into a gap of its own width.
constexpr float tolerance = 0.01f;

// A convex shape in world coordinates.
struct Piece {
    std::vector<Vec2> points{};
    float radius = 0.0f;
    std::uint64_t layer = 0;
    std::uint64_t mask = 0;
    float gap = 0.0f;                 // what moves: the space that it leaves
    std::optional<Vec2> outside{};    // an outline only blocks from this side
    std::optional<Vec2> oneWayUp{};

    float left() const { return std::ranges::min(points, {}, &Vec2::x).x - radius; }
    float right() const { return std::ranges::max(points, {}, &Vec2::x).x + radius; }
};

class Layers {
public:
    explicit Layers(const PhysicsSettings& settings) : settings_(settings) {}

    void apply(const std::string& name, Piece& piece) const {
        const std::size_t own = indexOf(name);
        piece.layer = std::uint64_t{1} << own;
        piece.mask = ~std::uint64_t{0};
        for (const auto& pair : settings_.ignore) {
            const std::size_t a = indexOf(pair[0]);
            const std::size_t b = indexOf(pair[1]);
            if (a == own || b == own) {
                piece.mask &= ~(std::uint64_t{1} << (a == own ? b : a));
            }
        }
    }

private:
    // As in the simulation, a name that does not exist means the first layer.
    std::size_t indexOf(const std::string& name) const {
        const auto it = std::ranges::find(settings_.layers, collie::currentName(settings_.aliases, name));
        return it == settings_.layers.end() ? 0 : static_cast<std::size_t>(it - settings_.layers.begin());
    }

    const PhysicsSettings& settings_;
};

void addPieces(std::vector<Piece>& pieces, const ColliderShape& shape, const Affine2& matrix, const Piece& common) {
    std::vector<Vec2> points;
    for (const Vec2 point : shape.points) {
        points.push_back(matrix.transformPoint(point));
    }
    const float radius = shape.radius * std::max(length(matrix.xAxis), length(matrix.yAxis));
    const bool finite = std::ranges::all_of(points, [](Vec2 p) { return b2IsValidVec2(toBox(p)); });
    if (points.empty() || !finite || !std::isfinite(radius)) {
        return;
    }
    Piece piece = common;
    if (shape.oneWay) {
        piece.oneWayUp = normalized(matrix.yAxis);
    }
    if (shape.kind != ColliderShape::Kind::Chain && shape.kind != ColliderShape::Kind::OpenChain) {
        piece.points = std::move(points);
        piece.radius = radius;
        pieces.push_back(std::move(piece));
        return;
    }
    if (matrix.determinant() < 0) {
        std::ranges::reverse(points);  // keeps solid areas on the left
    }
    const bool closed = shape.kind == ColliderShape::Kind::Chain;
    const std::size_t count = points.size();
    for (std::size_t i = closed ? 0 : 1; closed ? i < count : i + 2 < count; ++i) {
        const Vec2 from = points[i];
        const Vec2 to = points[(i + 1) % count];
        piece.points = {from, to};
        piece.outside = Vec2{to.y - from.y, from.x - to.x};
        pieces.push_back(piece);
    }
}

// How far the upper piece can go down until it touches the lower one.
std::optional<float> distanceBetween(const Piece& upper, const Piece& lower) {
    const float narrow = std::min(tolerance, (upper.right() - upper.left()) * 0.25f);
    if (upper.left() + narrow >= lower.right() || upper.right() - narrow <= lower.left()) {
        return std::nullopt;
    }
    // Close to zero, positions are more precise.
    const Vec2 origin = upper.points.front();
    const auto proxy = [&](const Piece& piece) {
        std::vector<b2Vec2> points;
        for (const Vec2 point : piece.points) {
            points.push_back(toBox(point - origin));
        }
        return b2MakeProxy(points.data(), static_cast<int>(points.size()), 0.0f);
    };
    b2DistanceInput input{};
    input.proxyA = proxy(lower);
    input.proxyB = proxy(upper);
    input.transform = b2Transform_identity;
    input.useRadii = false;

    // The nearest points give a line that the upper piece cannot cross before it touches. Going down to that line never
    // goes too far, and comes closer to the contact each time.
    constexpr int maximumSteps = 64;
    constexpr float precise = 1e-5f;
    const float radii = upper.radius + lower.radius;
    float down = -tolerance;
    std::optional<Vec2> contact;
    for (int i = 0; i < maximumSteps; ++i) {
        input.transform.p = {0.0f, -down};
        b2SimplexCache cache = b2_emptySimplexCache;
        const b2DistanceOutput output = b2ComputeShapeDistance(&input, &cache, nullptr, 0);
        const float space = output.distance - radii;
        const Vec2 normal = fromBox(output.normal);
        if (i == 0 && (output.distance <= 0.0f || space < 0.0f)) {
            return std::nullopt;  // already inside
        }
        if (output.distance <= precise) {
            break;  // two shapes with corners touch, and the last normal is that of the contact
        }
        if (normal.y <= 0.0f) {
            return std::nullopt;  // the other piece is above
        }
        contact = normal;
        const float step = (space - upper.gap) / normal.y;
        down += step;
        if (std::abs(step) < precise) {
            break;
        }
    }
    if (!contact || (lower.outside && dot(*contact, *lower.outside) < 0.0f) ||
        (lower.oneWayUp && dot(*contact, *lower.oneWayUp) < detail::oneWayFacing)) {
        return std::nullopt;
    }
    return down;
}

// A character is stopped by its capsule, and not by the colliders that move with it.
bool belongsToCharacter(const GameObject& object) {
    for (const GameObject* owner = &object; owner; owner = owner->parent()) {
        const auto* controller = owner->getComponent<CharacterController>();
        if (controller && controller->isActive()) {
            return true;
        }
        const auto* rigidbody = owner->getComponent<Rigidbody>();
        if (rigidbody && rigidbody->isActive()) {
            return false;
        }
    }
    return false;
}

bool isInside(const GameObject& object, const GameObject& root, std::span<const Handle<GameObject>> others = {}) {
    for (const GameObject* at = &object; at; at = at->parent()) {
        if (at == &root || std::ranges::find(others, at->handle()) != others.end()) {
            return true;
        }
    }
    return false;
}

}  // namespace

std::optional<float> distanceToGround(corgi::World& world, GameObject& object, const PhysicsSettings& settings,
                                      const GroundOptions& options) {
    const Layers layers(settings);
    std::vector<Piece> moved;
    std::vector<Piece> ground;
    world.each<Collider>([&](Collider& collider) {
        const bool own = isInside(collider.gameObject(), object);
        const bool character = belongsToCharacter(collider.gameObject());
        if (collider.isTrigger() || character || (!own && isInside(collider.gameObject(), object, options.ignored))) {
            return;
        }
        Piece common;
        layers.apply(collider.layer(), common);
        for (const ColliderShape& shape : collider.shapes()) {
            addPieces(own ? moved : ground, shape, collider.transform().worldMatrix(), common);
        }
    });
    world.each<CharacterController>([&](CharacterController& controller) {
        if (!isInside(controller.gameObject(), object)) {
            return;
        }
        Piece common;
        layers.apply(controller.layer(), common);
        common.gap = detail::restingGap;
        const Vec2 scale = controller.transform().worldScale();
        addPieces(moved, controller.shape(),
                  Affine2::fromTransform(controller.transform().worldPosition(), 0.0f,
                                         {std::abs(scale.x), std::abs(scale.y)}),
                  common);
    });
    if (moved.empty() && options.picture) {
        const Vec2 low = options.picture->min();
        const Vec2 high = options.picture->max();
        moved.push_back({.points = {low, {high.x, low.y}, high, {low.x, high.y}},
                         .layer = ~std::uint64_t{0},
                         .mask = ~std::uint64_t{0}});
    }

    std::optional<float> nearest;
    for (const Piece& upper : moved) {
        for (const Piece& lower : ground) {
            if ((upper.mask & lower.layer) == 0) {
                continue;
            }
            if (const auto distance = distanceBetween(upper, lower); distance && (!nearest || *distance < *nearest)) {
                nearest = distance;
            }
        }
    }
    return nearest;
}

}  // namespace mutt::boxer
