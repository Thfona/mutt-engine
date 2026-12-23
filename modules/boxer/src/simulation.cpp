#include "simulation.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <format>
#include <limits>
#include <utility>

#include "mutt/basenji/assert.h"
#include "mutt/beagle/log.h"
#include "mutt/beagle/statistics.h"

namespace mutt::boxer::detail {
namespace {

constexpr int subSteps = 4;
// Of a character, which only matters to what touches it.
constexpr float characterFriction = 0.6f;
// Differences below this come from rounding.
constexpr float matrixTolerance = 1e-4f;
// The smallest shape that Box2D can handle well.
constexpr float smallest = 0.01f;

b2BodyType toBox(BodyType type) {
    switch (type) {
        case BodyType::Dynamic: return b2_dynamicBody;
        case BodyType::Kinematic: return b2_kinematicBody;
        case BodyType::Static: break;
    }
    return b2_staticBody;
}

b2WorldTransform toBox(const Transform::Pose& pose) {
    return {b2ToPos({pose.position.x, pose.position.y}), b2MakeRot(toRadians(pose.rotation))};
}

Affine2 poseMatrix(const Transform::Pose& pose) {
    return Affine2::fromTransform(pose.position, toRadians(pose.rotation), {1, 1});
}

bool similar(Vec2 a, Vec2 b) {
    const float scale = 1.0f + std::max({std::abs(a.x), std::abs(a.y), std::abs(b.x), std::abs(b.y)});
    return std::abs(a.x - b.x) <= matrixTolerance * scale && std::abs(a.y - b.y) <= matrixTolerance * scale;
}

bool similar(const Affine2& a, const Affine2& b) {
    return similar(a.xAxis, b.xAxis) && similar(a.yAxis, b.yAxis) && similar(a.translation, b.translation);
}

int depthOf(const GameObject& object) {
    int depth = 0;
    for (const GameObject* parent = object.parent(); parent; parent = parent->parent()) {
        ++depth;
    }
    return depth;
}

template <class Contacts>
bool touches(const Contacts& contacts, Handle<Component> other) {
    return std::ranges::any_of(contacts, [&](const auto& contact) { return contact.other == other; });
}

Handle<GameObject> parentOf(const GameObject& object) {
    return object.parent() ? object.parent()->handle() : Handle<GameObject>{};
}

}  // namespace

Simulation::Simulation(corgi::World& world, const PhysicsSettings& settings) : world_(world) {
    b2WorldDef definition = b2DefaultWorldDef();
    definition.gravity = toBox(settings.gravity);
    box_ = b2CreateWorld(&definition);

    const std::size_t count = settings.layers.size();
    const std::uint64_t all = (std::uint64_t{1} << count) - 1;
    masks_.assign(count, all);
    for (std::size_t i = 0; i < count; ++i) {
        layers_[settings.layers[i]] = static_cast<int>(i);
    }
    for (const auto& [old, current] : settings.aliases) {
        layers_[old] = layers_.at(current);
    }
    for (const auto& pair : settings.ignore) {
        const auto a = static_cast<std::size_t>(layers_.at(pair[0]));
        const auto b = static_cast<std::size_t>(layers_.at(pair[1]));
        masks_[a] &= ~(std::uint64_t{1} << b);
        masks_[b] &= ~(std::uint64_t{1} << a);
    }
}

Simulation::~Simulation() { b2DestroyWorld(box_); }

void Simulation::setGravity(Vec2 gravity) {
    b2World_SetGravity(box_, toBox(gravity));
    // Sleeping bodies would not notice.
    for (const auto& [key, body] : bodies_) {
        if (body->type == BodyType::Dynamic) {
            b2Body_SetAwake(body->id, true);
        }
    }
}

// --- Keeping the bodies up to date -------------------------------------------------------------------------------

std::pair<std::uint64_t, std::uint64_t> Simulation::layerBits(const std::string& layer, const GameObject& object) {
    int index = 0;
    if (const auto it = layers_.find(layer); it != layers_.end()) {
        index = it->second;
    } else {
        MUTT_LOG_ERROR("boxer", "\"{}\" uses the collision layer \"{}\", which is not in the project file", object.name(),
                       layer);
    }
    return {std::uint64_t{1} << index, masks_[static_cast<std::size_t>(index)]};
}

// The nearest active Rigidbody or CharacterController on the object or an ancestor.
Body* Simulation::findOwner(Component& collider) {
    for (const GameObject* object = &collider.gameObject(); object; object = object->parent()) {
        const CharacterController* controller = object->getComponent<CharacterController>();
        const Rigidbody* rigidbody = object->getComponent<Rigidbody>();
        for (const Component* owner : {static_cast<const Component*>(controller), static_cast<const Component*>(rigidbody)}) {
            if (!owner || !owner->isActive()) {
                continue;
            }
            if (const auto it = bodies_.find(owner->handle()); it != bodies_.end()) {
                return it->second.get();
            }
        }
    }
    return nullptr;
}

void Simulation::refresh() {
    if (structure_ == world_.structureRevision()) {
        return;
    }
    structure_ = world_.structureRevision();
    for (const auto& [key, body] : bodies_) {
        body->seen = false;
    }
    for (const auto& [key, shapes] : shapes_) {
        shapes->seen = false;
    }

    const auto addBody = [&](Component& component, Body::Owner owner) -> Body& {
        auto& slot = bodies_[component.handle()];
        if (!slot) {
            slot = std::make_unique<Body>();
            slot->owner = owner;
            slot->key = component.handle();
        }
        GameObject& object = component.gameObject();
        slot->object = object.handle();
        slot->gameObject = &object;
        slot->component = &component;
        slot->depth = depthOf(object);
        slot->seen = true;
        return *slot;
    };
    const auto addShapes = [&](Component& component, Body& body) {
        auto& slot = shapes_[component.handle()];
        if (!slot) {
            slot = std::make_unique<Shapes>();
            slot->key = component.handle();
        }
        if (slot->body != &body) {
            destroyParts(*slot);
            slot->body = &body;
        }
        slot->object = component.gameObject().handle();
        slot->component = &component;
        slot->seen = true;
    };

    world_.each<CharacterController>([&](CharacterController& controller) {
        GameObject& object = controller.gameObject();
        if (object.getComponent<CharacterController>() != &controller) {
            if (!bodies_.contains(controller.handle())) {
                MUTT_LOG_WARN("boxer", "\"{}\" has several CharacterControllers", object.name());
            }
        }
        if (const Rigidbody* rigidbody = object.getComponent<Rigidbody>();
            rigidbody && rigidbody->isActive() && !bodies_.contains(controller.handle())) {
            MUTT_LOG_WARN("boxer",
                          "\"{}\" has a CharacterController and a Rigidbody. The Rigidbody is ignored, because a "
                          "character is moved by its controller",
                          object.name());
        }
        addShapes(controller, addBody(controller, Body::Owner::Character));
        characters_.try_emplace(controller.handle());
    });
    world_.each<Rigidbody>([&](Rigidbody& rigidbody) {
        const CharacterController* controller = rigidbody.gameObject().getComponent<CharacterController>();
        if (!controller || !controller->isActive()) {
            addBody(rigidbody, Body::Owner::Rigidbody);
        }
    });
    world_.each<Collider>([&](Collider& collider) {
        Body* owner = findOwner(collider);
        addShapes(collider, owner ? *owner : addBody(collider, Body::Owner::Collider));
    });

    // Shapes first, because destroying a body also destroys its shapes.
    std::erase_if(shapes_, [&](auto& entry) {
        Shapes& shapes = *entry.second;
        if (shapes.seen) {
            return false;
        }
        destroyParts(shapes);
        return true;
    });
    std::erase_if(bodies_, [&](auto& entry) {
        Body& body = *entry.second;
        if (body.seen) {
            return false;
        }
        // The component may be gone already.
        if (Component* component = world_.find(body.key)) {
            component->transform().setFixedStepMover(false);
            if (auto* rigidbody = dynamic_cast<Rigidbody*>(component)) {
                rigidbody->body_ = nullptr;
                rigidbody->velocity_ = {};
                rigidbody->angularVelocity_ = 0.0f;
            }
        }
        if (B2_IS_NON_NULL(body.id)) {
            b2Body_WakeTouching(body.id);
            b2DestroyBody(body.id);
        }
        characters_.erase(body.key);
        return true;
    });

    bodiesByDepth_.clear();
    for (const auto& [key, body] : bodies_) {
        bodiesByDepth_.push_back(body.get());
    }
    std::ranges::stable_sort(bodiesByDepth_, {}, &Body::depth);
}

void Simulation::refreshBody(Body& body, float seconds) {
    Transform& transform = body.gameObject->transform();
    auto* rigidbody = body.owner == Body::Owner::Rigidbody ? static_cast<Rigidbody*>(body.component) : nullptr;
    const BodyType type = rigidbody                                  ? rigidbody->bodyType()
                          : body.owner == Body::Owner::Character ? BodyType::Kinematic
                                                                     : BodyType::Static;
    const bool created = B2_IS_NULL(body.id);
    if (created) {
        b2BodyDef definition = b2DefaultBodyDef();
        body.pose = transform.worldPose();
        const b2WorldTransform pose = toBox(body.pose);
        definition.position = pose.p;
        definition.rotation = pose.q;
        definition.type = toBox(type);
        definition.userData = &body;
        body.id = b2CreateBody(box_, &definition);
        body.type = type;
        body.local = transform.localMatrix();
        body.parent = parentOf(*body.gameObject);
        body.teleports = transform.teleportCount();
        transform.setFixedStepMover(type != BodyType::Static);
    }

    if (rigidbody && (created || body.revision != rigidbody->revision_)) {
        body.revision = rigidbody->revision_;
        if (body.type != type) {
            body.type = type;
            b2Body_SetType(body.id, toBox(type));
            transform.setFixedStepMover(type != BodyType::Static);
        }
        b2Body_SetMotionLocks(body.id, {false, false, rigidbody->fixedRotation()});
        b2Body_SetGravityScale(body.id, rigidbody->gravityScale());
        b2Body_SetLinearDamping(body.id, rigidbody->linearDamping());
        b2Body_SetAngularDamping(body.id, rigidbody->angularDamping());
        body.massChanged = true;
        if (type != BodyType::Static) {
            b2Body_SetAwake(body.id, true);
        }
    }

    // Did gameplay code move the object? See the table in docs/specs/boxer.md §2.1.
    const bool teleported = body.teleports != transform.teleportCount();
    const Affine2 local = transform.localMatrix();
    const Handle<GameObject> parent = parentOf(*body.gameObject);
    const bool touched = teleported || local != body.local || parent != body.parent;
    Transform::Pose pose = transform.worldPose();
    if (body.type == BodyType::Dynamic && !touched && pose != body.pose) {
        // Only an ancestor moved. Physics owns the world pose, so the object stays where it is.
        transform.setWorldPose(body.pose);
        pose = body.pose;
    }
    const bool moved = pose != body.pose;
    if (body.type == BodyType::Kinematic && !created) {
        Vec2 velocity;
        float angular = 0.0f;
        if (rigidbody) {
            velocity = rigidbody->velocity_;
            angular = toRadians(rigidbody->angularVelocity_);
        }
        // A character that was moved by anything but its controller teleports.
        const bool jumped =
            teleported || (body.owner == Body::Owner::Character && (body.jumped || pose != body.expected));
        if (moved && !jumped) {
            b2Body_SetTargetTransform(body.id, toBox(pose), seconds, true);
        } else if (moved || jumped) {
            b2Body_SetTransform(body.id, toBox(pose).p, toBox(pose).q);
            b2Body_WakeTouching(body.id);
            transform.resetFixedPose();
        }
        if (!moved || jumped) {
            b2Body_SetLinearVelocity(body.id, toBox(velocity));
            b2Body_SetAngularVelocity(body.id, angular);
        }
    } else if ((moved || teleported) && !created) {
        if (body.type == BodyType::Static) {
            b2Body_WakeTouching(body.id);
        }
        b2Body_SetTransform(body.id, toBox(pose).p, toBox(pose).q);
        if (body.type == BodyType::Dynamic) {
            b2Body_SetAwake(body.id, true);
            transform.resetFixedPose();
        }
    }
    body.pose = body.expected = pose;
    body.jumped = false;
    body.local = transform.localMatrix();
    body.parent = parent;
    body.teleports = transform.teleportCount();

    if (rigidbody && created) {
        rigidbody->body_ = &body;
        b2Body_SetLinearVelocity(body.id, toBox(rigidbody->velocity_));
        b2Body_SetAngularVelocity(body.id, toRadians(rigidbody->angularVelocity_));
    }
}

void Simulation::destroyPart(Shapes::Part& part) {
    if (part.ids.empty()) {
        return;
    }
    b2Body_WakeTouching(b2Shape_GetBody(part.ids.front()));
    for (const b2ShapeId id : part.ids) {
        forgetShape(id);
    }
    if (B2_IS_NON_NULL(part.chain)) {
        b2DestroyChain(part.chain);
    } else {
        b2DestroyShape(part.ids.front(), false);
    }
    part.ids.clear();
}

void Simulation::destroyParts(Shapes& shapes) {
    for (auto& [id, group] : shapes.groups) {
        for (Shapes::Part& part : group.parts) {
            destroyPart(part);
        }
    }
    shapes.groups.clear();
}

void Simulation::createParts(Shapes& shapes, std::vector<Shapes::Part>& parts, std::vector<ColliderShape> wanted) {
    b2ShapeDef definition = b2DefaultShapeDef();
    definition.material.friction = shapes.friction;
    definition.material.restitution = shapes.restitution;
    definition.density = shapes.trigger ? 0.0f : 1.0f;
    definition.isSensor = shapes.trigger;
    definition.enableSensorEvents = true;
    // Contacts of hidden bodies are found while the character moves.
    definition.enableContactEvents = !shapes.trigger;
    definition.updateBodyMass = false;
    definition.filter.categoryBits = shapes.layer;
    definition.filter.maskBits = shapes.mask | queryBit;
    if (!shapes.trigger && shapes.body->owner != Body::Owner::Character) {
        definition.filter.maskBits |= characterBit;
    }

    const Affine2& matrix = shapes.matrix;
    const float largest = std::max(length(matrix.xAxis), length(matrix.yAxis));
    const auto complain = [&] {
        MUTT_LOG_ERROR("boxer", "a collider of \"{}\" is too small or not convex, so it was left out",
                       shapes.component->gameObject().name());
    };
    for (ColliderShape& shape : wanted) {
        Shapes::Part part;
        std::vector<b2Vec2> points;
        for (const Vec2 point : shape.points) {
            points.push_back(toBox(matrix.transformPoint(point)));
        }
        const bool finite = std::ranges::all_of(points, [](b2Vec2 p) { return b2IsValidVec2(p); }) &&
                            std::isfinite(shape.radius * largest);
        const float radius = shape.radius * largest;
        const auto add = [&](b2ShapeId id) { part.ids.push_back(id); };
        switch (shape.kind) {
            case ColliderShape::Kind::Circle: {
                if (!finite || radius < smallest * 0.5f) {
                    complain();
                    break;
                }
                const b2Circle circle{points[0], radius};
                add(b2CreateCircleShape(shapes.body->id, &definition, &circle));
                break;
            }
            case ColliderShape::Kind::Capsule: {
                if (!finite || radius < smallest * 0.5f) {
                    complain();
                    break;
                }
                if (b2Distance(points[0], points[1]) < smallest) {
                    const b2Circle circle{b2Lerp(points[0], points[1], 0.5f), radius};
                    add(b2CreateCircleShape(shapes.body->id, &definition, &circle));
                } else {
                    const b2Capsule capsule{points[0], points[1], radius};
                    add(b2CreateCapsuleShape(shapes.body->id, &definition, &capsule));
                }
                break;
            }
            case ColliderShape::Kind::Polygon: {
                const b2Hull hull =
                    finite && points.size() >= 3 && points.size() <= B2_MAX_POLYGON_VERTICES
                        ? b2ComputeHull(points.data(), static_cast<int>(points.size()))
                        : b2Hull{};
                if (hull.count < 3) {
                    complain();
                    break;
                }
                const b2Polygon polygon = b2MakePolygon(&hull, 0.0f);
                add(b2CreatePolygonShape(shapes.body->id, &definition, &polygon));
                break;
            }
            case ColliderShape::Kind::Chain:
            case ColliderShape::Kind::OpenChain: {
                const bool closed = shape.kind == ColliderShape::Kind::Chain;
                bool usable = finite && points.size() >= (closed ? std::size_t{3} : std::size_t{4});
                for (std::size_t i = closed ? 0 : 1; usable && i < points.size(); ++i) {
                    usable = b2Distance(points[i], points[i == 0 ? points.size() - 1 : i - 1]) > B2_LINEAR_SLOP;
                }
                if (!usable) {
                    complain();
                    break;
                }
                if (matrix.determinant() < 0) {
                    std::ranges::reverse(points);  // keeps solid areas on the left
                }
                b2ChainDef chain = b2DefaultChainDef();
                chain.points = points.data();
                chain.pointCount = static_cast<int>(points.size());
                chain.isLoop = closed;
                if (!closed) {
                    ++chain.points;
                    chain.pointCount -= 2;
                    chain.ghost1 = points.front();
                    chain.ghost2 = points.back();
                }
                chain.filter = definition.filter;
                chain.enableSensorEvents = true;
                chain.materials = &definition.material;
                chain.materialCount = 1;
                part.chain = b2CreateChain(shapes.body->id, &chain);
                part.ids.resize(static_cast<std::size_t>(b2Chain_GetSegmentCount(part.chain)));
                b2Chain_GetSegments(part.chain, part.ids.data(), static_cast<int>(part.ids.size()));
                break;
            }
        }
        for (const b2ShapeId id : part.ids) {
            byShape_[b2StoreShapeId(id)] = &shapes;
        }
        part.shape = std::move(shape);
        parts.push_back(std::move(part));
    }
}

void Simulation::refreshShapes(Shapes& shapes) {
    Body& body = *shapes.body;
    Affine2 matrix;
    if (body.owner == Body::Owner::Character && body.component == shapes.component) {
        // A character stays upright, whatever the rotation of its object is. The body has that rotation.
        const Vec2 scale = shapes.component->transform().worldScale();
        matrix = Affine2::fromTransform({}, -toRadians(body.pose.rotation), {std::abs(scale.x), std::abs(scale.y)});
    } else {
        matrix = *poseMatrix(body.pose).inverse() * shapes.component->transform().worldMatrix();
    }
    const auto* collider = dynamic_cast<const Collider*>(shapes.component);
    const auto* controller = collider ? nullptr : static_cast<const CharacterController*>(shapes.component);
    const std::uint32_t revision = collider ? collider->revision() : controller->revision_;
    const bool sameMatrix = similar(matrix, shapes.matrix);
    if (shapes.built && revision == shapes.revision && sameMatrix) {
        return;
    }
    shapes.revision = revision;
    const auto [layer, mask] =
        layerBits(collider ? collider->layer() : controller->layer(), shapes.component->gameObject());
    const bool trigger = collider && collider->isTrigger();
    const bool keep = shapes.built && sameMatrix && layer == shapes.layer && mask == shapes.mask && trigger == shapes.trigger;
    if (!keep) {
        shapes.matrix = matrix;
        shapes.layer = layer;
        shapes.mask = mask;
        shapes.trigger = trigger;
        shapes.built = true;
    }
    const float friction = collider ? collider->friction() : characterFriction;
    const float restitution = collider ? collider->restitution() : 0.0f;
    const bool newMaterial = friction != shapes.friction || restitution != shapes.restitution;
    shapes.friction = friction;
    shapes.restitution = restitution;
    if (!keep) {
        destroyParts(shapes);
    }
    const std::vector<ShapeGroup> groups =
        collider ? collider->shapeGroups() : std::vector<ShapeGroup>{{0, controller->revision_}};
    std::erase_if(shapes.groups, [&](auto& entry) {
        if (std::ranges::binary_search(groups, entry.first, {}, &ShapeGroup::id)) {
            return false;
        }
        for (Shapes::Part& part : entry.second.parts) {
            destroyPart(part);
        }
        return true;
    });
    for (const ShapeGroup& wantedGroup : groups) {
        const auto [entry, isNew] = shapes.groups.try_emplace(wantedGroup.id);
        Shapes::Group& group = entry->second;
        if (isNew || group.version != wantedGroup.version) {
            group.version = wantedGroup.version;
            std::vector<ColliderShape> wanted =
                collider ? collider->shapesIn(wantedGroup.id) : std::vector<ColliderShape>{controller->shape()};
            // Shapes that stay the same are kept, together with their contacts.
            std::vector<Shapes::Part> kept;
            for (Shapes::Part& part : group.parts) {
                if (const auto it = std::ranges::find(wanted, part.shape); it != wanted.end()) {
                    wanted.erase(it);
                    kept.push_back(std::move(part));
                } else {
                    destroyPart(part);
                }
            }
            group.parts = std::move(kept);
            createParts(shapes, group.parts, std::move(wanted));
        }
        if (newMaterial) {
            for (const Shapes::Part& part : group.parts) {
                for (const b2ShapeId id : part.ids) {
                    b2Shape_SetFriction(id, friction);
                    b2Shape_SetRestitution(id, restitution);
                }
            }
        }
    }
    body.massChanged = body.massChanged || body.type != BodyType::Static;
    if (newMaterial) {
        materialsChanged_ = true;
        // What rests on it may start to slide.
        b2Body_WakeTouching(body.id);
        if (body.type == BodyType::Dynamic) {
            b2Body_SetAwake(body.id, true);
        }
    }
}

void Simulation::updateMass(Body& body) {
    if (!body.massChanged) {
        return;
    }
    body.massChanged = false;
    // The shapes decide where the mass is, and the property decides how much there is.
    b2Body_UpdateMassFromShapes(body.id);
    if (body.type != BodyType::Dynamic) {
        return;
    }
    b2MassData data = b2Body_GetMassData(body.id);
    const float mass = static_cast<Rigidbody*>(body.component)->mass();
    if (data.mass > 0.0f) {
        data.rotationalInertia *= mass / data.mass;
    } else {
        // Without solid colliders, the body behaves like a disc with a radius of half a unit.
        data.rotationalInertia = mass * 0.125f;
    }
    data.mass = mass;
    b2Body_SetMassData(body.id, data);
}

// --- Stepping ----------------------------------------------------------------------------------------------------

void Simulation::step(float seconds) {
    MUTT_STAT_TIME("boxer/step");
    refresh();
    for (Body* body : bodiesByDepth_) {
        refreshBody(*body, seconds);
    }
    for (const auto& [key, shapes] : shapes_) {
        refreshShapes(*shapes);
    }
    for (Body* body : bodiesByDepth_) {
        updateMass(*body);
        if (body->owner == Body::Owner::Rigidbody) {
            auto& waiting = static_cast<Rigidbody*>(body->component)->waiting_;
            for (const Rigidbody::Push& entry : waiting) {
                push(*body, entry);
            }
            waiting.clear();
        }
    }
    // Box2D does not look at bodies that touch and barely move again, so it would miss their new materials.
    const float recycleDistance = b2World_GetContactRecycleDistance(box_);
    if (materialsChanged_) {
        b2World_SetContactRecycleDistance(box_, 0.0f);
    }
    b2World_Step(box_, seconds, subSteps);
    if (std::exchange(materialsChanged_, false)) {
        b2World_SetContactRecycleDistance(box_, recycleDistance);
    }
    MUTT_STAT_LEVEL("boxer/activeBodies", b2World_GetAwakeBodyCount(box_));
    writePoses();
    collectEvents();
}

void Simulation::writePoses() {
    for (Body* body : bodiesByDepth_) {
        if (body->type == BodyType::Static) {
            continue;
        }
        Transform& transform = body->gameObject->transform();
        const bool physicsMoves =
            body->type == BodyType::Dynamic ||
            (body->owner == Body::Owner::Rigidbody && b2Body_IsAwake(body->id) &&
             static_cast<Rigidbody*>(body->component)->velocity_ != Vec2{}) ||
            (body->owner == Body::Owner::Rigidbody &&
             static_cast<Rigidbody*>(body->component)->angularVelocity_ != 0.0f);
        if (physicsMoves) {
            const b2WorldTransform box = b2Body_GetTransform(body->id);
            const b2WorldTransform old = toBox(body->pose);
            const bool moved = b2Distance(b2ToVec2(box.p), b2ToVec2(old.p)) > 0.0f || box.q.c != old.q.c ||
                               box.q.s != old.q.s;
            // An ancestor that physics moved takes this object along, which has to be undone.
            if (moved || transform.worldPose() != body->pose) {
                const Transform::Pose pose{fromBox(b2ToVec2(box.p)), box.q.c == old.q.c && box.q.s == old.q.s
                                                                         ? body->pose.rotation
                                                                         : toDegrees(b2Rot_GetAngle(box.q))};
                transform.setWorldPose(pose);
            }
        }
        if (physicsMoves) {
            // Read back, because converting to local values and back rounds.
            body->pose = transform.worldPose();
            body->local = transform.localMatrix();
        }
        transform.recordFixedPose();
    }
}

// --- Rigidbody ---------------------------------------------------------------------------------------------------

Vec2 Simulation::velocity(const Body& body) { return fromBox(b2Body_GetLinearVelocity(body.id)); }

float Simulation::angularVelocity(const Body& body) { return toDegrees(b2Body_GetAngularVelocity(body.id)); }

void Simulation::setVelocity(const Rigidbody& rigidbody) {
    if (rigidbody.body_->type == BodyType::Dynamic) {
        b2Body_SetLinearVelocity(rigidbody.body_->id, toBox(rigidbody.velocity_));
    }
}

void Simulation::setAngularVelocity(const Rigidbody& rigidbody) {
    if (rigidbody.body_->type == BodyType::Dynamic) {
        b2Body_SetAngularVelocity(rigidbody.body_->id, toRadians(rigidbody.angularVelocity_));
    }
}

void Simulation::push(const Body& body, const Rigidbody::Push& push) {
    using Kind = Rigidbody::Push::Kind;
    if (body.type != BodyType::Dynamic) {
        return;
    }
    const b2Vec2 vector = toBox(push.vector);
    switch (push.kind) {
        case Kind::Force:
            if (push.point) {
                b2Body_ApplyForce(body.id, vector, b2ToPos(toBox(*push.point)), true);
            } else {
                b2Body_ApplyForceToCenter(body.id, vector, true);
            }
            break;
        case Kind::Impulse:
            if (push.point) {
                b2Body_ApplyLinearImpulse(body.id, vector, b2ToPos(toBox(*push.point)), true);
            } else {
                b2Body_ApplyLinearImpulseToCenter(body.id, vector, true);
            }
            break;
        case Kind::Torque: b2Body_ApplyTorque(body.id, push.amount, true); break;
        case Kind::AngularImpulse: b2Body_ApplyAngularImpulse(body.id, push.amount, true); break;
    }
}

// --- Events ------------------------------------------------------------------------------------------------------

Shapes* Simulation::shapesOf(b2ShapeId shape) const {
    const auto it = byShape_.find(b2StoreShapeId(shape));
    return it == byShape_.end() ? nullptr : it->second;
}

void Simulation::changed(const ColliderPair& pair, Touch& touch) {
    if (!touch.changed) {
        touch.changed = true;
        changes_.push_back(pair);
    }
}

void Simulation::addTouch(b2ShapeId a, b2ShapeId b, bool trigger, Vec2 point, Vec2 normal) {
    const Shapes* first = shapesOf(a);
    const Shapes* second = shapesOf(b);
    if (!first || !second) {
        return;
    }
    ColliderPair pair{first->key, second->key};
    if (ComponentLess{}(pair.second, pair.first)) {
        std::swap(pair.first, pair.second);
        std::swap(first, second);
        normal = -normal;
    }
    std::pair shapes{b2StoreShapeId(a), b2StoreShapeId(b)};
    if (shapes.second < shapes.first) {
        std::swap(shapes.first, shapes.second);
    }
    // Two triggers find each other twice.
    if (!shapeTouches_.emplace(shapes, pair).second) {
        return;
    }
    Touch& touch = touches_[pair];
    if (touch.count++ == 0) {
        touch.objects[0] = first->object;
        touch.objects[1] = second->object;
        touch.trigger = trigger;
        touch.point = point;
        touch.normal = normal;
    }
    changed(pair, touch);
}

void Simulation::removeTouch(const ColliderPair& pair) {
    if (const auto it = touches_.find(pair); it != touches_.end()) {
        --it->second.count;
        changed(pair, it->second);
    }
}

void Simulation::forgetShape(b2ShapeId shape) {
    const std::uint64_t id = b2StoreShapeId(shape);
    byShape_.erase(id);
    std::erase_if(shapeTouches_, [&](const auto& entry) {
        if (entry.first.first != id && entry.first.second != id) {
            return false;
        }
        removeTouch(entry.second);
        return true;
    });
}

void Simulation::collectEvents() {
    const auto remove = [&](b2ShapeId a, b2ShapeId b) {
        std::pair shapes{b2StoreShapeId(a), b2StoreShapeId(b)};
        if (shapes.second < shapes.first) {
            std::swap(shapes.first, shapes.second);
        }
        if (const auto it = shapeTouches_.find(shapes); it != shapeTouches_.end()) {
            removeTouch(it->second);
            shapeTouches_.erase(it);
        }
    };
    const auto isHidden = [&](b2ShapeId shape) {
        const Shapes* shapes = shapesOf(shape);
        return shapes && shapes->body->key == shapes->key && shapes->body->owner == Body::Owner::Character;
    };

    const b2ContactEvents contacts = b2World_GetContactEvents(box_);
    for (int i = 0; i < contacts.endCount; ++i) {
        remove(contacts.endEvents[i].shapeIdA, contacts.endEvents[i].shapeIdB);
    }
    for (int i = 0; i < contacts.beginCount; ++i) {
        const b2ContactBeginTouchEvent& event = contacts.beginEvents[i];
        if (isHidden(event.shapeIdA) || isHidden(event.shapeIdB)) {
            continue;
        }
        Vec2 point;
        Vec2 normal;
        if (b2Contact_IsValid(event.contactId)) {
            const b2Manifold manifold = b2Contact_GetData(event.contactId).manifold;
            normal = -fromBox(manifold.normal);
            const b2Pos center = b2Body_GetWorldCenter(b2Shape_GetBody(event.shapeIdA));
            for (int p = 0; p < manifold.pointCount; ++p) {
                point += fromBox(b2ToVec2(b2OffsetPos(center, manifold.points[p].anchorA))) /
                         static_cast<float>(manifold.pointCount);
            }
        }
        addTouch(event.shapeIdA, event.shapeIdB, false, point, normal);
    }

    // Two triggers can see each other, and then both report the end.
    const b2SensorEvents sensors = b2World_GetSensorEvents(box_);
    for (int i = 0; i < sensors.endCount; ++i) {
        remove(sensors.endEvents[i].sensorShapeId, sensors.endEvents[i].visitorShapeId);
    }
    for (int i = 0; i < sensors.beginCount; ++i) {
        addTouch(sensors.beginEvents[i].sensorShapeId, sensors.beginEvents[i].visitorShapeId, true, {}, {});
    }

    // Characters report what they touched while moving. One that did not move still touches the same things.
    for (auto& [key, character] : characters_) {
        std::erase_if(character.touching, [&](const ColliderPair& pair) {
            const Handle<Component> other = pair.first == key ? pair.second : pair.first;
            const bool still = shapes_.contains(other) &&
                               (!character.moved || touches(character.contacts, other));
            if (!still) {
                removeTouch(pair);
            }
            return !still;
        });
        for (const CharacterContact& contact : character.contacts) {
            const bool swapped = ComponentLess{}(contact.other, key);
            const ColliderPair pair = swapped ? ColliderPair{contact.other, key} : ColliderPair{key, contact.other};
            if (std::ranges::find(character.touching, pair) != character.touching.end() || !shapes_.contains(contact.other)) {
                continue;
            }
            Touch& touch = touches_[pair];
            touch.count = 1;
            touch.objects[swapped ? 1 : 0] = shapes_.at(key)->object;
            touch.objects[swapped ? 0 : 1] = contact.object;
            touch.point = contact.point;
            touch.normal = swapped ? -contact.normal : contact.normal;
            character.touching.push_back(pair);
            changed(pair, touch);
        }
        character.contacts.clear();
        character.moved = false;
    }
    // Touches of a character that is gone.
    for (auto& [pair, touch] : touches_) {
        if (touch.count > 0 && (!shapes_.contains(pair.first) || !shapes_.contains(pair.second))) {
            touch.count = 0;
            changed(pair, touch);
        }
    }
}

void Simulation::sendEvents() {
    struct Report {
        ColliderPair pair;
        Touch touch;
        bool begin = false;
    };
    // Handlers may change the simulation, so the list is complete before the first one runs.
    std::vector<Report> reports;
    for (const ColliderPair& pair : changes_) {
        const auto it = touches_.find(pair);
        Touch& touch = it->second;
        touch.changed = false;
        const bool touching = touch.count > 0;
        if (touching != touch.reported) {
            touch.reported = touching;
            reports.push_back({pair, touch, touching});
        }
        if (!touching) {
            touches_.erase(it);
        }
    }
    changes_.clear();

    const auto send = [&]<class Event>(Event event) {
        Event mirrored = event;
        std::swap(mirrored.self, mirrored.other);
        std::swap(mirrored.selfCollider, mirrored.otherCollider);
        if constexpr (requires { event.normal; }) {
            mirrored.normal = -mirrored.normal;
        }
        if (GameObject* object = world_.find(event.self)) {
            object->events().emit(event);
        }
        if (GameObject* object = world_.find(mirrored.self)) {
            object->events().emit(mirrored);
        }
        world_.events().emit(std::move(event));
    };
    for (const auto& [pair, touch, begin] : reports) {
        const auto [a, b] = touch.objects;
        if (touch.trigger) {
            if (begin) {
                send(TriggerBegin{a, b, pair.first, pair.second});
            } else {
                send(TriggerEnd{a, b, pair.first, pair.second});
            }
        } else if (begin) {
            send(CollisionBegin{a, b, pair.first, pair.second, touch.point, touch.normal});
        } else {
            send(CollisionEnd{a, b, pair.first, pair.second});
        }
    }
}

// --- Characters --------------------------------------------------------------------------------------------------

namespace {

struct Surface {
    b2ShapeId shape;
    b2Plane plane;  // the offset is how far the capsule is inside, and negative for a gap
    Vec2 point;     // relative to the origin
};

// Surfaces are noticed from this distance.
constexpr float noticeDistance = 0.01f;
// The space left between the capsule and a surface. Without it, the movement cast stops at every joint between two
// shapes that form one flat surface.
constexpr float restingGap = 0.0025f;

std::vector<Surface> findSurfaces(b2WorldId world, b2Pos origin, b2Capsule capsule, b2QueryFilter filter) {
    std::vector<Surface> surfaces;
    capsule.radius += noticeDistance;
    b2World_CollideMover(
        world, origin, &capsule, filter,
        [](b2ShapeId shape, const b2PlaneResult* result, void* context) {
            // The normal is not usable if the middle of the capsule is inside a shape.
            if (b2IsNormalized(result->plane.normal)) {
                static_cast<std::vector<Surface>*>(context)->push_back(
                    {shape, {result->plane.normal, result->plane.offset - noticeDistance}, fromBox(result->point)});
            }
            return true;
        },
        &surfaces);

    // Outlines only block from outside.
    std::erase_if(surfaces, [](const Surface& surface) {
        if (b2Shape_GetType(surface.shape) != b2_chainSegmentShape) {
            return false;
        }
        const b2Segment segment = b2Shape_GetChainSegment(surface.shape).segment;
        const b2Vec2 edge = b2Body_GetWorldVector(b2Shape_GetBody(surface.shape), b2Sub(segment.point2, segment.point1));
        return b2Dot(surface.plane.normal, b2RightPerp(edge)) < 0.0f;
    });

    // Where two shapes form one flat surface, the capsule also finds the corner of the one next to it. Its slanted
    // normal would be a bump that does not exist. Such a corner lies on the surface below the capsule.
    const std::vector<Surface> all = surfaces;
    std::erase_if(surfaces, [&](const Surface& corner) {
        return std::ranges::any_of(all, [&](const Surface& surface) {
            const Vec2 normal = fromBox(surface.plane.normal);
            return surface.plane.offset > corner.plane.offset &&
                   dot(normal, fromBox(corner.plane.normal)) < 0.9999f &&
                   dot(normal, fromBox(corner.plane.normal)) > 0.0f &&
                   std::abs(dot(normal, corner.point - surface.point)) < noticeDistance * 0.5f;
        });
    });
    return surfaces;
}

}  // namespace

MoveResult Simulation::move(CharacterController& controller, Vec2 velocity, float seconds) {
    Transform& transform = controller.transform();
    const Vec2 scale = transform.worldScale();
    const float largest = std::max(std::abs(scale.x), std::abs(scale.y));
    const ColliderShape shape = controller.shape();
    const auto scaled = [&](Vec2 point) {
        return toBox(Vec2{point.x * std::abs(scale.x), point.y * std::abs(scale.y)});
    };
    const b2Capsule capsule{scaled(shape.points[0]), scaled(shape.points[1]), shape.radius * largest};
    const auto known = shapes_.find(controller.handle());
    const bool built = known != shapes_.end() && known->second->built;
    const std::uint64_t mask =
        built ? known->second->mask : layerBits(controller.layer(), controller.gameObject()).second;
    Body* body = built ? known->second->body : nullptr;
    const b2QueryFilter filter{characterBit, mask};
    MoveResult result;
    result.velocity = velocity;
    if (capsule.radius <= smallest || !b2IsValidVec2(capsule.center1) || !std::isfinite(velocity.x) ||
        !std::isfinite(velocity.y)) {
        MUTT_LOG_ERROR("boxer", "\"{}\" cannot move, because its size or velocity is not valid",
                       controller.gameObject().name());
        return result;
    }

    const Transform::Pose startPose = transform.worldPose();
    const Vec2 start = startPose.position;
    const Vec2 target = start + velocity * seconds;
    Vec2 position = start;
    std::vector<Surface> surfaces;
    std::vector<b2CollisionPlane> planes;
    constexpr int maximumRounds = 5;
    for (int round = 0; round < maximumRounds; ++round) {
        const b2Pos origin = b2ToPos(toBox(position));
        surfaces = findSurfaces(box_, origin, capsule, filter);
        planes.clear();
        for (const Surface& surface : surfaces) {
            // The solver leaves a slop inside the surface, which is added here to end up outside.
            planes.push_back({{surface.plane.normal, surface.plane.offset + B2_LINEAR_SLOP + restingGap}, FLT_MAX, 0.0f,
                              true});
        }
        const b2PlaneSolverResult solved = b2SolvePlanes(toBox(target - position), planes.data(),
                                                         static_cast<int>(planes.size()));
        const float fraction = b2World_CastMover(box_, origin, &capsule, solved.delta, filter);
        const Vec2 delta = fromBox(solved.delta) * fraction;
        position += delta;
        if (lengthSquared(delta) < 1e-6f) {
            break;
        }
    }
    result.velocity = fromBox(
        b2ClipVector(toBox(velocity), planes.data(), static_cast<int>(planes.size())));

    const float groundLimit = std::cos(toRadians(controller.maxGroundAngle())) - 1e-4f;
    for (std::size_t i = 0; i < surfaces.size(); ++i) {
        const Vec2 normal = fromBox(surfaces[i].plane.normal);
        // Moving away from a surface that is still close does not count.
        if (planes[i].push <= 0.0f && dot(velocity, normal) > 1e-3f) {
            continue;
        }
        if (normal.y >= groundLimit) {
            if (!result.grounded || normal.y > result.groundNormal.y) {
                result.groundNormal = normal;
            }
            result.grounded = true;
        } else if (normal.y < -0.01f) {
            result.hitCeiling = true;
        } else {
            result.hitWall = true;
        }
    }

    if (position != start) {
        transform.setWorldPose({position, transform.worldRotation()});
    }
    if (body) {
        body->jumped = body->jumped || startPose != body->expected;
        body->expected = transform.worldPose();
    }
    Character& character = characters_[controller.handle()];
    character.moved = true;
    for (const Surface& surface : surfaces) {
        if (const Shapes* other = shapesOf(surface.shape);
            other && !touches(character.contacts, other->key)) {
            character.contacts.push_back(
                {other->key, other->object, position + surface.point, fromBox(surface.plane.normal)});
        }
    }
    return result;
}

// --- Queries -----------------------------------------------------------------------------------------------------

Result<Simulation::Filter> Simulation::filter(const PhysicsService::Options& options) const {
    Filter filter;
    filter.world = &world_;
    filter.box.categoryBits = queryBit;
    filter.box.maskBits = ~std::uint64_t{0};
    if (!options) {
        return filter;
    }
    filter.triggers = options->includeTriggers.value_or(false);
    filter.ignore = world_.find(options->ignore);
    if (options->layers) {
        filter.box.maskBits = 0;
        for (const std::string& layer : *options->layers) {
            const auto it = layers_.find(layer);
            if (it == layers_.end()) {
                return Error(ErrorCode::InvalidArgument, std::format("there is no collision layer called \"{}\"", layer));
            }
            filter.box.maskBits |= std::uint64_t{1} << it->second;
        }
    }
    return filter;
}

namespace {

bool accepts(const Simulation::Filter& filter, b2ShapeId shape, const Shapes* shapes) {
    if (!shapes || (!filter.triggers && b2Shape_IsSensor(shape))) {
        return false;
    }
    // Something destroyed since the last step cannot be used by gameplay code any more.
    const GameObject* object = filter.world->find(shapes->object);
    if (!object) {
        return false;
    }
    return !filter.ignore || (object != filter.ignore && !object->isDescendantOf(*filter.ignore));
}

}  // namespace

std::vector<Hit> Simulation::cast(Vec2 from, Vec2 to, const b2ShapeProxy* shape, const Filter& filter) const {
    struct Context {
        const Simulation& simulation;
        const Filter& filter;
        float length;
        std::vector<Hit> hits;
    };
    Context context{*this, filter, distance(from, to), {}};
    const auto callback = [](b2ShapeId id, b2Pos point, b2Vec2 normal, float fraction, void* user) -> float {
        Context& c = *static_cast<Context*>(user);
        const Shapes* shapes = c.simulation.shapesOf(id);
        if (!accepts(c.filter, id, shapes)) {
            return -1.0f;
        }
        const Hit hit{shapes->object, shapes->key, fromBox(b2ToVec2(point)), fromBox(normal), fraction * c.length};
        const auto same = std::ranges::find(c.hits, hit.collider, &Hit::collider);
        if (same == c.hits.end()) {
            c.hits.push_back(hit);
        } else if (hit.distance < same->distance) {
            *same = hit;
        }
        return 1.0f;
    };
    const b2Pos origin = b2ToPos(toBox(from));
    const b2Vec2 translation = toBox(to - from);
    if (!b2IsValidVec2(b2ToVec2(origin)) || !b2IsValidVec2(translation)) {
        return {};
    }
    if (shape) {
        b2World_CastShape(box_, origin, shape, translation, filter.box, callback, &context);
    } else if (context.length > 0.0f) {
        b2World_CastRay(box_, origin, translation, filter.box, callback, &context);
    }
    std::ranges::sort(context.hits, [](const Hit& a, const Hit& b) {
        return a.distance != b.distance ? a.distance < b.distance : ComponentLess{}(a.collider, b.collider);
    });
    return std::move(context.hits);
}

std::vector<Handle<Component>> Simulation::overlap(Vec2 center, const b2ShapeProxy& shape, const Filter& filter) const {
    struct Context {
        const Simulation& simulation;
        const Filter& filter;
        std::vector<Handle<Component>> found;
    };
    Context context{*this, filter, {}};
    const auto callback = [](b2ShapeId id, void* user) {
        Context& c = *static_cast<Context*>(user);
        const Shapes* shapes = c.simulation.shapesOf(id);
        if (accepts(c.filter, id, shapes)) {
            c.found.push_back(shapes->key);
        }
        return true;
    };
    const b2Pos origin = b2ToPos(toBox(center));
    if (!b2IsValidVec2(b2ToVec2(origin))) {
        return {};
    }
    b2World_OverlapShape(box_, origin, &shape, filter.box, callback, &context);
    std::ranges::sort(context.found, ComponentLess{});
    const auto repeated = std::ranges::unique(context.found);
    context.found.erase(repeated.begin(), repeated.end());
    return std::move(context.found);
}

// --- Debug drawing -----------------------------------------------------------------------------------------------

void Simulation::drawDebug(beagle::DebugDraw& draw) const {
    constexpr Color contactColor{1.0f, 0.85f, 0.1f, 1.0f};
    constexpr Color groundColor{0.3f, 1.0f, 0.4f, 1.0f};
    std::vector<b2ContactData> contacts;
    for (const Body* body : bodiesByDepth_) {
        if (body->type != BodyType::Dynamic) {
            continue;
        }
        contacts.resize(static_cast<std::size_t>(b2Body_GetContactCapacity(body->id)));
        const int count = b2Body_GetContactData(body->id, contacts.data(), static_cast<int>(contacts.size()));
        for (const b2ContactData& contact : std::span(contacts).first(static_cast<std::size_t>(count))) {
            const b2Pos center = b2Body_GetWorldCenter(b2Shape_GetBody(contact.shapeIdA));
            for (int i = 0; i < contact.manifold.pointCount; ++i) {
                const Vec2 point = fromBox(b2ToVec2(b2OffsetPos(center, contact.manifold.points[i].anchorA)));
                draw.circle("physics", point, 0.05f, contactColor);
                draw.line("physics", point, point + fromBox(contact.manifold.normal) * 0.25f, contactColor);
            }
        }
    }
    world_.each<CharacterController>([&](CharacterController& controller) {
        if (controller.grounded()) {
            const Vec2 feet = controller.transform().worldPosition() + controller.offset() -
                              Vec2{0, controller.size().y * 0.5f};
            draw.line("physics", feet, feet + controller.lastResult().groundNormal * 0.5f, groundColor);
        }
    });
}

}  // namespace mutt::boxer::detail
