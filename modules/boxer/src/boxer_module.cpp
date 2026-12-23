#include "mutt/boxer/boxer_module.h"

#include <algorithm>
#include <format>

#include "mutt/collie/serialize.h"
#include "physics_debug_draw.h"
#include "simulation.h"

namespace mutt::boxer {
namespace {

using collie::Attr;
using corgi::Phase;

class StepSystem final : public corgi::System {
public:
    Phase phase() const override { return Phase::Physics; }
    void run(corgi::World& world, const corgi::FrameTime& time) override {
        world.service<PhysicsService>()->simulation().step(time.fixedDelta);
    }
};

class EventSystem final : public corgi::System {
public:
    Phase phase() const override { return Phase::PhysicsEvents; }
    void run(corgi::World& world, const corgi::FrameTime&) override {
        world.service<PhysicsService>()->simulation().sendEvents();
    }
};

template <class T>
void registerShapeCollider(collie::TypeBuilder<T> builder) {
    builder.template base<Collider>()
        .property("offset", &T::offset, &T::setOffset, Attr::tooltip("Centre of the shape, relative to the object"))
        .property("isTrigger", &T::isTrigger, &T::setTrigger, Attr::tooltip("Detects others without stopping them"));
}

template <class Event>
collie::TypeBuilder<Event> registerEvent(collie::TypeRegistry& registry, const char* name, const char* description) {
    return registry.event<Event>(name)
        .description(description)
        .property("self", &Event::self, Attr::tooltip("The GameObject that receives the event"))
        .property("other", &Event::other, Attr::tooltip("The other GameObject. It may already be destroyed"))
        .property("selfCollider", &Event::selfCollider, Attr::tooltip("The collider or CharacterController of self"))
        .property("otherCollider", &Event::otherCollider, Attr::tooltip("The collider or CharacterController of other"));
}

}  // namespace

void BoxerModule::registerTypes(collie::TypeRegistry& registry) {
    registry_ = &registry;
    registry.struct_<PhysicsSettings>("PhysicsSettings")
        .description("The \"physics\" section of the project file.")
        .property("gravity", &PhysicsSettings::gravity, Attr::tooltip("Acceleration of dynamic bodies"))
        .property("layers", &PhysicsSettings::layers, Attr::tooltip("Names of up to 32 collision layers"))
        .property("ignore", &PhysicsSettings::ignore, Attr::tooltip("Pairs of layers that do not interact"));

    registry.enum_<BodyType>("BodyType")
        .description("How a Rigidbody moves.")
        .value("dynamic", BodyType::Dynamic)
        .value("kinematic", BodyType::Kinematic)
        .value("static", BodyType::Static);
    registry.component<Rigidbody>("Rigidbody")
        .category("Physics")
        .description("Lets physics move an object, or lets an object push others.")
        .property("bodyType", &Rigidbody::bodyType, &Rigidbody::setBodyType,
                  Attr::tooltip("dynamic is moved by physics, kinematic by scripts, and static stays in place"))
        .property("mass", &Rigidbody::mass, &Rigidbody::setMass, Attr::min(0.001), Attr::max(1e6))
        .property("gravityScale", &Rigidbody::gravityScale, &Rigidbody::setGravityScale,
                  Attr::tooltip("How strongly gravity acts. 0 floats"))
        .property("linearDamping", &Rigidbody::linearDamping, &Rigidbody::setLinearDamping, Attr::min(0), Attr::max(1e6),
                  Attr::tooltip("How quickly movement slows down"))
        .property("angularDamping", &Rigidbody::angularDamping, &Rigidbody::setAngularDamping, Attr::min(0),
                  Attr::max(1e6), Attr::tooltip("How quickly rotation slows down"))
        .property("fixedRotation", &Rigidbody::fixedRotation, &Rigidbody::setFixedRotation,
                  Attr::tooltip("Collisions do not turn the body"))
        .property("velocity", &Rigidbody::velocity, &Rigidbody::setVelocity, Attr::transient(),
                  Attr::tooltip("World units per second"))
        .property("angularVelocity", &Rigidbody::angularVelocity, &Rigidbody::setAngularVelocity, Attr::transient(),
                  Attr::tooltip("Degrees per second, counterclockwise"))
        .method("applyForce", &Rigidbody::applyForce, {"force", "point"},
                "Pushes for one fixed step. Without a world point, it acts on the centre of mass.")
        .method("applyImpulse", &Rigidbody::applyImpulse, {"impulse", "point"},
                "Changes the velocity at once by the impulse divided by the mass.")
        .method("applyTorque", &Rigidbody::applyTorque, {"torque"}, "Turns the body for one fixed step.")
        .method("applyAngularImpulse", &Rigidbody::applyAngularImpulse, {"impulse"},
                "Changes the angular velocity at once.");

    registry.component<Collider>("Collider")
        .category("Physics")
        .description("Base of everything that is solid or a trigger.")
        .property("layer", &Collider::layer, &Collider::setLayer, Attr::tooltip("A collision layer of the project"),
                  Attr::choices("collisionLayers"))
        .property("friction", &Collider::friction, &Collider::setFriction, Attr::min(0), Attr::max(1e6),
                  Attr::tooltip("How much it slows down what slides on it. 0 is ice"))
        .property("restitution", &Collider::restitution, &Collider::setRestitution, Attr::min(0), Attr::max(1),
                  Attr::tooltip("How strongly it bounces. 0 does not bounce, and 1 keeps all speed"));
    const auto size = Attr::tooltip("Width and height");
    const auto oneWay = Attr::tooltip("Blocks only what lands on its top. A trigger never blocks");
    registerShapeCollider(registry.component<BoxCollider>("BoxCollider")
                              .description("A rectangle.")
                              .property("size", &BoxCollider::size, &BoxCollider::setSize, size)
                              .property("oneWay", &BoxCollider::isOneWay, &BoxCollider::setOneWay, oneWay));
    registerShapeCollider(registry.component<CircleCollider>("CircleCollider")
                              .description("A circle.")
                              .property("radius", &CircleCollider::radius, &CircleCollider::setRadius, Attr::min(0.005)));
    registerShapeCollider(registry.component<CapsuleCollider>("CapsuleCollider")
                              .description("A rectangle with round ends, vertical or horizontal.")
                              .property("size", &CapsuleCollider::size, &CapsuleCollider::setSize, size));
    registerShapeCollider(registry.component<PolygonCollider>("PolygonCollider")
                              .description("A convex shape.")
                              .property("points", &PolygonCollider::points, &PolygonCollider::setPoints,
                                        Attr::tooltip("3 to 8 points that form a convex shape"))
                              .property("oneWay", &PolygonCollider::isOneWay, &PolygonCollider::setOneWay, oneWay));

    registry.struct_<MoveResult>("MoveResult")
        .description("What happened when a character moved.")
        .property("velocity", &MoveResult::velocity, Attr::tooltip("What is left after motion into surfaces is removed"))
        .property("grounded", &MoveResult::grounded, Attr::tooltip("Whether the character stands on something"))
        .property("hitWall", &MoveResult::hitWall)
        .property("hitCeiling", &MoveResult::hitCeiling)
        .property("groundNormal", &MoveResult::groundNormal, Attr::tooltip("Zero if the character is in the air"))
        .property("groundVelocity", &MoveResult::groundVelocity,
                  Attr::tooltip("Of the surface under the character. Zero if it does not move"));
    registry.component<CharacterController>("CharacterController")
        .category("Physics")
        .description("Moves a character that is stopped by colliders but not pushed by physics.")
        .property("size", &CharacterController::size, &CharacterController::setSize,
                  Attr::tooltip("Width and height of the capsule. The height is at least the width"))
        .property("offset", &CharacterController::offset, &CharacterController::setOffset,
                  Attr::tooltip("Centre of the capsule, relative to the object"))
        .property("layer", &CharacterController::layer, &CharacterController::setLayer,
                  Attr::tooltip("A collision layer of the project"), Attr::choices("collisionLayers"))
        .property("maxGroundAngle", &CharacterController::maxGroundAngle, &CharacterController::setMaxGroundAngle,
                  Attr::min(0), Attr::max(89), Attr::tooltip("The steepest surface to stand on, in degrees"))
        .property("snapDistance", &CharacterController::snapDistance, &CharacterController::setSnapDistance, Attr::min(0),
                  Attr::max(10), Attr::tooltip("How far down the character follows the ground, such as onto a slope"))
        .property("hasGround", &CharacterController::hasGround, &CharacterController::setHasGround,
                  Attr::tooltip("Turn this off in games seen from above. Every surface is then a wall"))
        .property("grounded", &CharacterController::grounded, Attr::tooltip("The result of the last move"))
        .method("move", &CharacterController::move, {"velocity", "dt"},
                "Moves by velocity * dt as far as possible. Call it in OnFixedUpdate.")
        .method("dropThrough", &CharacterController::dropThrough, {},
                "Falls through the one-way platforms that the character stands on.");

    registry.struct_<QueryOptions>("QueryOptions")
        .description("Settings of a physics query.")
        .property("layers", &QueryOptions::layers, Attr::tooltip("Names of the layers to include. All by default"))
        .property("includeTriggers", &QueryOptions::includeTriggers, Attr::tooltip("Whether to report triggers"))
        .property("ignore", &QueryOptions::ignore,
                  Attr::tooltip("A GameObject to skip, together with its descendants"));
    registry.struct_<Hit>("Hit")
        .description("Something that a physics query found.")
        .property("gameObject", &Hit::gameObject)
        .property("collider", &Hit::collider, Attr::tooltip("The collider or CharacterController"))
        .property("point", &Hit::point)
        .property("normal", &Hit::normal, Attr::tooltip("Points away from the collider"))
        .property("distance", &Hit::distance, Attr::tooltip("From the start of the query"));
    registry.service<PhysicsService>("Physics")
        .description("Questions about the physics world, as of the last physics step.")
        .property("gravity", &PhysicsService::gravity, &PhysicsService::setGravity)
        .method("raycast", &PhysicsService::raycast, {"from", "to", "options"}, "The nearest hit on a line, or nil.")
        .method("raycastAll", &PhysicsService::raycastAll, {"from", "to", "options"},
                "All hits on a line, nearest first.")
        .method("overlapBox", &PhysicsService::overlapBox, {"center", "size", "options"}, "The colliders in a box.")
        .method("overlapCircle", &PhysicsService::overlapCircle, {"center", "radius", "options"},
                "The colliders in a circle.")
        .method("overlapPoint", &PhysicsService::overlapPoint, {"point", "options"}, "The colliders at a point.")
        .method("castBox", &PhysicsService::castBox, {"from", "to", "size", "options"},
                "The nearest hit of a box that moves along a line, or nil.")
        .method("castCircle", &PhysicsService::castCircle, {"from", "to", "radius", "options"},
                "The nearest hit of a circle that moves along a line, or nil.");

    registerEvent<CollisionBegin>(registry, "CollisionBegin", "Two solid colliders touch.")
        .property("point", &CollisionBegin::point)
        .property("normal", &CollisionBegin::normal, Attr::tooltip("Points away from the other collider"));
    registerEvent<CollisionEnd>(registry, "CollisionEnd", "Two solid colliders stop touching.");
    registerEvent<TriggerBegin>(registry, "TriggerBegin", "A collider enters a trigger.");
    registerEvent<TriggerEnd>(registry, "TriggerEnd", "A collider leaves a trigger.");
}

Result<PhysicsSettings> readPhysicsSettings(const collie::TypeRegistry& registry, const collie::Value& section) {
    const collie::Object* object = section.asObject();
    collie::Object data = object ? *object : collie::Object();
    auto aliases = collie::takeAliases(data);
    if (!aliases) {
        return std::move(aliases).error().withContext("physics");
    }
    MUTT_TRY_ASSIGN(PhysicsSettings settings,
                    collie::readStruct<PhysicsSettings>(registry, object ? collie::Value(std::move(data)) : section,
                                                        "physics"));
    settings.aliases = std::move(aliases).value();
    const auto& layers = settings.layers;
    if (layers.empty() || layers.size() > 32) {
        return Error(ErrorCode::InvalidData, "physics.layers must have 1 to 32 names");
    }
    for (auto it = layers.begin(); it != layers.end(); ++it) {
        if (it->empty() || std::find(layers.begin(), it, *it) != it) {
            return Error(ErrorCode::InvalidData, std::format("physics.layers contains an empty or repeated name: \"{}\"", *it));
        }
    }
    if (auto checked = collie::checkAliases(settings.aliases, layers); !checked) {
        return std::move(checked).error().withContext("physics");
    }
    for (auto& pair : settings.ignore) {
        if (pair.size() != 2) {
            return Error(ErrorCode::InvalidData, "each entry of physics.ignore must have two layer names");
        }
        for (std::string& layer : pair) {
            layer = std::string(collie::currentName(settings.aliases, layer));
            if (std::ranges::find(layers, layer) == layers.end()) {
                return Error(ErrorCode::InvalidData,
                             std::format("physics.ignore uses the layer \"{}\", which is not in physics.layers", layer));
            }
        }
    }
    return settings;
}

Result<void> BoxerModule::configure(const collie::Value& section) {
    MUTT_TRY_ASSIGN(settings_, readPhysicsSettings(*registry_, section));
    return {};
}

void BoxerModule::addSystems(corgi::World& world) {
    world.addService<PhysicsService>(world, settings_);
    world.addSystem<StepSystem>();
    world.addSystem<EventSystem>();
    world.addSystem<PhysicsDebugDraw>();
}

}  // namespace mutt::boxer
