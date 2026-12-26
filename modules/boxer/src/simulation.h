#pragma once

#include <box2d/box2d.h>

#include <cstdint>
#include <map>
#include <memory_resource>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "mutt/boxer/character_controller.h"
#include "mutt/boxer/collider.h"
#include "mutt/boxer/physics_service.h"
#include "mutt/boxer/rigidbody.h"
#include "mutt/corgi/game_object.h"
#include "mutt/corgi/world.h"

// Everything that touches Box2D. See docs/specs/boxer.md.

namespace mutt::boxer::detail {

using corgi::Component;
using corgi::GameObject;
using corgi::Transform;

inline b2Vec2 toBox(Vec2 v) { return {v.x, v.y}; }
inline Vec2 fromBox(b2Vec2 v) { return {v.x, v.y}; }

struct ComponentLess {
    bool operator()(Handle<Component> a, Handle<Component> b) const {
        return a.index != b.index ? a.index < b.index : a.generation < b.generation;
    }
};

// The filter bits that are not layers.
inline constexpr std::uint64_t characterBit = std::uint64_t{1} << 63;  // character movement
inline constexpr std::uint64_t oneWayBit = std::uint64_t{1} << 62;     // characters that look for one-way colliders
inline constexpr std::uint64_t queryBit = std::uint64_t{1} << 61;      // queries by gameplay code

// The space left between the capsule of a character and a surface. Without it, the movement cast stops at every joint
// between two shapes that form one flat surface.
inline constexpr float restingGap = 0.0025f;
// The top of a one-way platform faces its up direction at least this much.
inline constexpr float oneWayFacing = 0.7f;

// One Box2D body: a Rigidbody, the hidden body of a character, or a collider without either.
struct Body {
    enum class Owner { Rigidbody, Character, Collider } owner = Owner::Collider;
    Handle<Component> key;
    Handle<GameObject> object;
    b2BodyId id = b2_nullBodyId;
    BodyType type = BodyType::Static;
    std::uint32_t revision = 0;
    int depth = 0;  // in the hierarchy
    bool massChanged = true;

    // The transform as it was after the last step, to notice when gameplay code changes it.
    Transform::Pose pose;
    Affine2 local;
    Handle<GameObject> parent;
    std::uint32_t teleports = 0;
    // Characters only: where the controller left the object, and whether something else moved it before that.
    Transform::Pose expected;
    bool jumped = false;

    // Valid during a step only, after refresh().
    GameObject* gameObject = nullptr;
    Component* component = nullptr;
    bool seen = false;
};

// The shapes of one collider or character.
struct Shapes {
    struct Part {
        ColliderShape shape;
        std::vector<b2ShapeId> ids;
        b2ChainId chain = b2_nullChainId;
    };
    struct Group {
        std::uint32_t version = 0;
        std::vector<Part> parts;
    };
    Handle<Component> key;
    Handle<GameObject> object;
    Body* body = nullptr;
    std::map<std::uint64_t, Group> groups;
    std::uint32_t revision = 0;
    std::uint64_t layer = 1;
    std::uint64_t mask = 0;
    float friction = 0.0f;
    float restitution = 0.0f;
    bool trigger = false;
    bool built = false;
    // From the space of the object to the space of the body.
    Affine2 matrix;

    Component* component = nullptr;
    bool seen = false;
};

class Simulation {
public:
    Simulation(corgi::World& world, const PhysicsSettings& settings);
    ~Simulation();
    Simulation(const Simulation&) = delete;
    Simulation& operator=(const Simulation&) = delete;

    // Sends changes to Box2D, runs one step, and writes the new poses back.
    void step(float seconds);
    void sendEvents();
    // Contacts and ground normals. Outlines are drawn without the simulation.
    void drawDebug(beagle::DebugDraw& draw) const;

    Vec2 gravity() const { return fromBox(b2World_GetGravity(box_)); }
    void setGravity(Vec2 gravity);

    // --- Rigidbody ---
    static Vec2 velocity(const Body& body);
    static float angularVelocity(const Body& body);
    static void setVelocity(const Rigidbody& rigidbody);
    static void setAngularVelocity(const Rigidbody& rigidbody);
    static void push(const Body& body, const Rigidbody::Push& push);

    // --- Characters ---
    MoveResult move(CharacterController& controller, Vec2 velocity, float seconds);
    void dropThrough(const CharacterController& controller);

    // --- Queries ---
    struct Filter {
        const corgi::World* world = nullptr;
        b2QueryFilter box{};
        bool triggers = false;
        const GameObject* ignore = nullptr;
    };
    Result<Filter> filter(const PhysicsService::Options& options) const;
    // The nearest hit for each collider, nearest first.
    // The nearest hit comes first. With onlyNearest, others can be missing.
    std::vector<Hit> cast(Vec2 from, Vec2 to, const b2ShapeProxy* shape, const Filter& filter, bool onlyNearest) const;
    std::vector<Handle<Component>> overlap(Vec2 center, const b2ShapeProxy& shape, const Filter& filter) const;

private:
    using ColliderPair = std::pair<Handle<Component>, Handle<Component>>;
    struct PairLess {
        bool operator()(const ColliderPair& a, const ColliderPair& b) const {
            const ComponentLess less;
            return a.first == b.first ? less(a.second, b.second) : less(a.first, b.first);
        }
    };
    // Two colliders that touch, possibly with several shapes.
    struct Touch {
        Handle<GameObject> objects[2];
        bool trigger = false;
        int count = 0;
        bool reported = false;
        bool changed = false;
        Vec2 point;
        Vec2 normal;  // away from the second
    };
    struct CharacterContact {
        Handle<Component> other;
        Handle<GameObject> object;
        Vec2 point;
        Vec2 normal;  // away from the other
    };
    struct Character {
        std::vector<CharacterContact> contacts;  // of the moves since the last step
        std::vector<ColliderPair> touching;
        bool moved = false;
        // What the character stands on, and the middle of its lower round end.
        b2BodyId ground = b2_nullBodyId;
        Vec2 foot;
        b2WorldTransform groundPose{};  // before the step
        std::vector<b2ShapeId> oneWayGround;
        std::vector<b2ShapeId> dropped;  // one-way shapes to fall through
    };
    class Mover;
    using ShapePair = std::pair<std::uint64_t, std::uint64_t>;

    // Makes the bodies and shapes match the active components.
    void refresh();
    void refreshBody(Body& body, float seconds);
    void refreshShapes(Shapes& shapes);
    void createParts(Shapes& shapes, std::vector<Shapes::Part>& parts, std::vector<ColliderShape> wanted);
    void destroyParts(Shapes& shapes);
    void destroyPart(Shapes::Part& part);
    void updateMass(Body& body);
    std::pair<std::uint64_t, std::uint64_t> layerBits(const std::string& layer, const GameObject& object);
    void writePoses();
    void carryCharacters();
    // Whether a body may touch a one-way shape.
    void preSolve(b2ShapeId a, b2ShapeId b, b2Manifold& manifold);
    bool preContinuous(b2ShapeId a, b2ShapeId b, Vec2 normal) const;
    // The side of a one-way shape that blocks.
    Vec2 upOf(b2ShapeId shape) const;
    void collectEvents();
    void addTouch(b2ShapeId a, b2ShapeId b, bool trigger, Vec2 point, Vec2 normal);
    void removeTouch(const ColliderPair& pair);
    void forgetShape(b2ShapeId shape);
    void changed(const ColliderPair& pair, Touch& touch);
    Body* findOwner(Component& collider);
    Shapes* shapesOf(b2ShapeId shape) const;

    corgi::World& world_;
    b2WorldId box_ = b2_nullWorldId;
    bool materialsChanged_ = false;
    std::unordered_map<std::string, int> layers_;
    std::vector<std::uint64_t> masks_;
    std::uint64_t structure_ = 0;

    // Ordered, so that results do not depend on addresses.
    std::map<Handle<Component>, std::unique_ptr<Body>, ComponentLess> bodies_;
    std::map<Handle<Component>, std::unique_ptr<Shapes>, ComponentLess> shapes_;
    std::vector<Body*> bodiesByDepth_;
    std::map<Handle<Component>, Character, ComponentLess> characters_;
    std::unordered_map<std::uint64_t, Shapes*> byShape_;

    struct TouchReport {
        ColliderPair pair;
        Touch touch;
        bool begin = false;
    };
    // Touches come and go all the time, so their memory is used again.
    std::pmr::unsynchronized_pool_resource touchMemory_;
    std::pmr::map<ColliderPair, Touch, PairLess> touches_{&touchMemory_};
    std::pmr::map<ShapePair, ColliderPair> shapeTouches_{&touchMemory_};
    std::vector<TouchReport> reports_;  // only used in sendEvents
    std::vector<ColliderPair> changes_;
    // Bodies on one-way shapes, and those that pass through one in this step.
    std::pmr::set<ShapePair> landed_{&touchMemory_};
    std::set<ShapePair> passing_;
    float stepSeconds_ = 0.0f;
};

}  // namespace mutt::boxer::detail
