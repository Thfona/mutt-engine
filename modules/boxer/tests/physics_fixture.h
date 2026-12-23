#pragma once

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "mutt/beagle/log.h"
#include "mutt/boxer/boxer_module.h"
#include "mutt/boxer/character_controller.h"
#include "mutt/boxer/collider.h"
#include "mutt/boxer/rigidbody.h"
#include "mutt/corgi/corgi_module.h"
#include "mutt/corgi/game_object.h"

namespace mutt::boxer::test {

using Catch::Approx;
using corgi::GameObject;
using corgi::Phase;

// Merged outlines, as a tilemap makes them.
class Outline final : public Collider {
public:
    std::vector<ColliderShape> shapes() const override { return shapes_; }
    void set(std::vector<std::vector<Vec2>> outlines) {
        shapes_.clear();
        for (auto& points : outlines) {
            shapes_.push_back({.kind = ColliderShape::Kind::Chain, .points = std::move(points)});
        }
        shapesChanged();
    }

private:
    std::vector<ColliderShape> shapes_;
};

// Runs a function in every fixed step, and writes down the events of its object.
class Script final : public corgi::Component {
public:
    std::function<void(float)> fixedUpdate;
    std::vector<std::string> events;
    std::vector<CollisionBegin> collisions;

    void listen() {
        subscribe<CollisionBegin>("CollisionBegin");
        subscribe<CollisionEnd>("CollisionEnd");
        subscribe<TriggerBegin>("TriggerBegin");
        subscribe<TriggerEnd>("TriggerEnd");
    }
    std::vector<std::string> take() { return std::exchange(events, {}); }

protected:
    void OnFixedUpdate(float dt) override {
        if (fixedUpdate) {
            fixedUpdate(dt);
        }
    }

private:
    template <class Event>
    void subscribe(const char* name) {
        gameObject().events().subscribe<Event>(*this, std::function<void(const Event&)>([this, name](const Event& e) {
            REQUIRE(e.self == gameObject().handle());
            const GameObject* other = world().find(e.other);
            events.push_back(std::string(name) + " " + (other ? other->name() : "gone"));
            if constexpr (std::is_same_v<Event, CollisionBegin>) {
                collisions.push_back(e);
            }
        }));
    }
};

struct Physics {
    newfoundland::FileSystem files;
    std::shared_ptr<beagle::MemorySink> log = std::make_shared<beagle::MemorySink>();
    collie::TypeRegistry registry;
    labrador::AssetManager assets{files, {"unused", "unused"}};
    BoxerModule module;
    std::unique_ptr<corgi::World> world;
    static constexpr float dt = 1.0f / 60.0f;

    explicit Physics(const std::string& section = R"({"gravity": [0, -10], "layers": ["default", "player", "enemy"]})",
                     corgi::WorldMode mode = corgi::WorldMode::Play) {
        basenji::setMainThread();
        beagle::logger().addSink(log);
        corgi::CorgiModule core;
        core.registerTypes(registry);
        module.registerTypes(registry);
        registry.component<Outline>("Outline").base<Collider>();
        registry.component<Script>("Script");
        REQUIRE(registry.finish().ok());
        REQUIRE(module.configure(*collie::parse(section)).ok());
        world = std::make_unique<corgi::World>(registry, assets, mode);
        module.addSystems(*world);
    }
    ~Physics() {
        world.reset();
        beagle::logger().removeSink(log.get());
    }

    PhysicsService& service() { return *world->service<PhysicsService>(); }
    GameObject& object(const std::string& name, Vec2 position = {}, GameObject* parent = nullptr) {
        GameObject* object = world->scene().createObject(name, parent);
        object->transform().setPosition(position);
        return *object;
    }
    GameObject& box(const std::string& name, Vec2 position, Vec2 size, GameObject* parent = nullptr) {
        GameObject& result = object(name, position, parent);
        result.addComponent<BoxCollider>()->setSize(size);
        return result;
    }
    // A box that physics moves.
    Rigidbody& body(const std::string& name, Vec2 position, Vec2 size = {1, 1}) {
        return *box(name, position, size).addComponent<Rigidbody>();
    }
    Script& script(GameObject& object, std::function<void(float)> function = {}) {
        Script* script = object.addComponent<Script>();
        script->fixedUpdate = std::move(function);
        script->listen();
        return *script;
    }

    void run(Phase phase) {
        corgi::FrameTime time;
        time.fixedDelta = dt;
        world->runPhase(phase, time);
    }
    void step(int count = 1) {
        run(Phase::Structure);
        run(Phase::Start);
        for (int i = 0; i < count; ++i) {
            run(Phase::FixedUpdate);
            run(Phase::Physics);
            run(Phase::PhysicsEvents);
        }
    }
};

inline Vec2 positionOf(const corgi::Component& component) { return component.transform().worldPosition(); }

}  // namespace mutt::boxer::test
