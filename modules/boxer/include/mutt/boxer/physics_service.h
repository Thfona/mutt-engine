#pragma once

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "mutt/basenji/handle.h"
#include "mutt/basenji/math.h"
#include "mutt/basenji/result.h"
#include "mutt/collie/aliases.h"
#include "mutt/collie/registry.h"
#include "mutt/corgi/world.h"

// See docs/specs/boxer.md §3 and §4.

namespace mutt::boxer {

namespace detail {
class Simulation;
}  // namespace detail

// The "physics" section of the project file.
struct PhysicsSettings {
    Vec2 gravity{0.0f, -10.0f};
    std::vector<std::string> layers{"default"};
    // Pairs of layers that do not interact.
    std::vector<std::vector<std::string>> ignore{};
    // Old names of layers.
    collie::Aliases aliases{};
};
Result<PhysicsSettings> readPhysicsSettings(const collie::TypeRegistry& registry, const collie::Value& section);

// --- Events ---
// selfCollider and otherCollider are a collider or a CharacterController. Normals point away from the other collider.

struct CollisionBegin {
    Handle<corgi::GameObject> self;
    Handle<corgi::GameObject> other;
    Handle<corgi::Component> selfCollider;
    Handle<corgi::Component> otherCollider;
    Vec2 point;
    Vec2 normal;
};
struct CollisionEnd {
    Handle<corgi::GameObject> self;
    Handle<corgi::GameObject> other;
    Handle<corgi::Component> selfCollider;
    Handle<corgi::Component> otherCollider;
};
struct TriggerBegin {
    Handle<corgi::GameObject> self;
    Handle<corgi::GameObject> other;
    Handle<corgi::Component> selfCollider;
    Handle<corgi::Component> otherCollider;
};
struct TriggerEnd {
    Handle<corgi::GameObject> self;
    Handle<corgi::GameObject> other;
    Handle<corgi::Component> selfCollider;
    Handle<corgi::Component> otherCollider;
};

// --- Queries ---

struct QueryOptions {
    // Empty means all layers.
    std::optional<std::vector<std::string>> layers{};
    std::optional<bool> includeTriggers{};
    // Skipped together with its descendants.
    Handle<corgi::GameObject> ignore{};
};

struct Hit {
    Handle<corgi::GameObject> gameObject;
    Handle<corgi::Component> collider;
    Vec2 point;
    // Points away from the collider. Zero if the query started inside it.
    Vec2 normal;
    // From the start of the query.
    float distance = 0.0f;
};

// What scripts know as Physics. There is one per world. Queries see the world as of the last physics step.
class PhysicsService final : public collie::Reflected {
public:
    PhysicsService(corgi::World& world, const PhysicsSettings& settings);
    ~PhysicsService() override;

    Vec2 gravity() const;
    void setGravity(Vec2 gravity);

    using Options = std::optional<QueryOptions>;
    // An unknown layer name is an error.
    Result<std::optional<Hit>> raycast(Vec2 from, Vec2 to, const Options& options = {}) const;
    Result<std::vector<Hit>> raycastAll(Vec2 from, Vec2 to, const Options& options = {}) const;
    Result<std::vector<Handle<corgi::Component>>> overlapBox(Vec2 center, Vec2 size, const Options& options = {}) const;
    Result<std::vector<Handle<corgi::Component>>> overlapCircle(Vec2 center, float radius,
                                                                const Options& options = {}) const;
    Result<std::vector<Handle<corgi::Component>>> overlapPoint(Vec2 point, const Options& options = {}) const;
    Result<std::optional<Hit>> castBox(Vec2 from, Vec2 to, Vec2 size, const Options& options = {}) const;
    Result<std::optional<Hit>> castCircle(Vec2 from, Vec2 to, float radius, const Options& options = {}) const;

    // Used by Boxer itself.
    detail::Simulation& simulation() const { return *simulation_; }

private:
    std::unique_ptr<detail::Simulation> simulation_;
};

}  // namespace mutt::boxer
