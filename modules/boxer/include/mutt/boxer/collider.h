#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "mutt/basenji/math.h"
#include "mutt/corgi/component.h"

// See docs/specs/boxer.md §2.

namespace mutt::boxer {

// A plain description of a shape, in the space of its object.
struct ColliderShape {
    enum class Kind {
        Circle,   // one point and a radius
        Capsule,  // two points and a radius
        Polygon,  // 3 to 8 points, counterclockwise and convex
        Chain,    // a closed outline without an inside. Solid areas are on the left of its direction
        OpenChain,  // a part of an outline. The first and last points are only the neighbours, which keeps joins smooth
    };
    Kind kind = Kind::Circle;
    std::vector<Vec2> points{};
    float radius = 0.0f;
    // Blocks only what comes from above, in the direction of the object's own up axis.
    bool oneWay = false;
    friend bool operator==(const ColliderShape&, const ColliderShape&) = default;
};

// A part of the shapes of a collider. The simulation asks again only for groups with a new version.
struct ShapeGroup {
    std::uint64_t id = 0;
    std::uint32_t version = 0;
    friend bool operator==(const ShapeGroup&, const ShapeGroup&) = default;
};

// Gives an object a solid or trigger area. It belongs to the nearest active Rigidbody or CharacterController on its
// object or an ancestor, and is static without one. Other modules derive from this, so they never need Box2D.
class Collider : public corgi::Component {
public:
    // A layer of the project file.
    const std::string& layer() const { return layer_; }
    void setLayer(std::string layer) {
        layer_ = std::move(layer);
        shapesChanged();
    }
    // 0 is ice. When two colliders touch, Box2D combines their values.
    float friction() const { return friction_; }
    void setFriction(float friction) {
        friction_ = friction;
        shapesChanged();
    }
    // 0 does not bounce, and 1 keeps all speed.
    float restitution() const { return restitution_; }
    void setRestitution(float restitution) {
        restitution_ = restitution;
        shapesChanged();
    }
    virtual bool isTrigger() const { return false; }
    virtual std::vector<ColliderShape> shapes() const = 0;
    // A collider with very many shapes divides them into groups, in ascending order of their IDs.
    virtual std::vector<ShapeGroup> shapeGroups() const { return {{0, revision_}}; }
    virtual std::vector<ColliderShape> shapesIn(std::uint64_t /*group*/) const { return shapes(); }

    // Increases with every change that the simulation must know about.
    std::uint32_t revision() const { return revision_; }

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::None; }
    // Derived classes call this after changing what shapes() returns. Shapes that stay the same are kept.
    void shapesChanged() { ++revision_; }

private:
    std::string layer_ = "default";
    float friction_ = 0.6f;
    float restitution_ = 0.0f;
    std::uint32_t revision_ = 0;
};

// Has a position and can be a trigger, which detects others without stopping them.
class ShapeCollider : public Collider {
public:
    Vec2 offset() const { return offset_; }
    void setOffset(Vec2 offset) {
        offset_ = offset;
        shapesChanged();
    }
    bool isTrigger() const final { return trigger_; }
    void setTrigger(bool trigger) {
        trigger_ = trigger;
        shapesChanged();
    }

private:
    Vec2 offset_;
    bool trigger_ = false;
};

class BoxCollider final : public ShapeCollider {
public:
    Vec2 size() const { return size_; }
    void setSize(Vec2 size) {
        size_ = size;
        shapesChanged();
    }
    // Blocks only what lands on it from above, in the direction of its own up axis. A trigger blocks nothing.
    bool isOneWay() const { return oneWay_; }
    void setOneWay(bool oneWay) {
        oneWay_ = oneWay;
        shapesChanged();
    }
    std::vector<ColliderShape> shapes() const override;

private:
    Vec2 size_{1.0f, 1.0f};
    bool oneWay_ = false;
};

class CircleCollider final : public ShapeCollider {
public:
    float radius() const { return radius_; }
    void setRadius(float radius) {
        radius_ = radius;
        shapesChanged();
    }
    std::vector<ColliderShape> shapes() const override;

private:
    float radius_ = 0.5f;
};

// Vertical if its height is larger than its width, and horizontal otherwise.
class CapsuleCollider final : public ShapeCollider {
public:
    Vec2 size() const { return size_; }
    void setSize(Vec2 size) {
        size_ = size;
        shapesChanged();
    }
    std::vector<ColliderShape> shapes() const override;

private:
    Vec2 size_{1.0f, 2.0f};
};

// The points can be given in either direction.
class PolygonCollider final : public ShapeCollider {
public:
    const std::vector<Vec2>& points() const { return points_; }
    // Refuses anything but 3 to 8 points that form a convex shape.
    Result<void> setPoints(std::vector<Vec2> points);
    // As in BoxCollider.
    bool isOneWay() const { return oneWay_; }
    void setOneWay(bool oneWay) {
        oneWay_ = oneWay;
        shapesChanged();
    }
    std::vector<ColliderShape> shapes() const override;

private:
    bool oneWay_ = false;
    std::vector<Vec2> points_{{-0.5f, -0.5f}, {0.5f, -0.5f}, {0.0f, 0.5f}};
};

// Whether 3 to 8 points form a convex shape without points that are too close together.
bool isConvex(const std::vector<Vec2>& points);

}  // namespace mutt::boxer
