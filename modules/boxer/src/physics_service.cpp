#include "mutt/boxer/physics_service.h"

#include <algorithm>
#include <cmath>

#include "simulation.h"

namespace mutt::boxer {
namespace {

using detail::Simulation;

b2ShapeProxy boxProxy(Vec2 size) {
    const Vec2 half{std::abs(size.x) * 0.5f, std::abs(size.y) * 0.5f};
    const b2Vec2 points[4] = {{-half.x, -half.y}, {half.x, -half.y}, {half.x, half.y}, {-half.x, half.y}};
    return b2MakeProxy(points, 4, 0.0f);
}

b2ShapeProxy circleProxy(float radius) {
    constexpr b2Vec2 center{0.0f, 0.0f};
    return b2MakeProxy(&center, 1, std::abs(radius));
}

std::optional<Hit> first(std::vector<Hit> hits) {
    return hits.empty() ? std::nullopt : std::optional(hits.front());
}

Result<void> checkSize(float a, float b = 0.0f) {
    if (!std::isfinite(a) || !std::isfinite(b)) {
        return Error(ErrorCode::InvalidArgument, "the size must be a finite number");
    }
    return {};
}

}  // namespace

PhysicsService::PhysicsService(corgi::World& world, const PhysicsSettings& settings)
    : simulation_(std::make_unique<Simulation>(world, settings)) {}
PhysicsService::~PhysicsService() = default;

Vec2 PhysicsService::gravity() const { return simulation_->gravity(); }
void PhysicsService::setGravity(Vec2 gravity) {
    if (std::isfinite(gravity.x) && std::isfinite(gravity.y)) {
        simulation_->setGravity(gravity);
    }
}

Result<std::optional<Hit>> PhysicsService::raycast(Vec2 from, Vec2 to, const Options& options) const {
    MUTT_TRY_ASSIGN(const Simulation::Filter filter, simulation_->filter(options));
    return first(simulation_->cast(from, to, nullptr, filter, true));
}

Result<std::vector<Hit>> PhysicsService::raycastAll(Vec2 from, Vec2 to, const Options& options) const {
    MUTT_TRY_ASSIGN(const Simulation::Filter filter, simulation_->filter(options));
    return simulation_->cast(from, to, nullptr, filter, false);
}

Result<std::vector<Handle<corgi::Component>>> PhysicsService::overlapBox(Vec2 center, Vec2 size,
                                                                         const Options& options) const {
    MUTT_TRY(checkSize(size.x, size.y));
    MUTT_TRY_ASSIGN(const Simulation::Filter filter, simulation_->filter(options));
    return simulation_->overlap(center, boxProxy(size), filter);
}

Result<std::vector<Handle<corgi::Component>>> PhysicsService::overlapCircle(Vec2 center, float radius,
                                                                            const Options& options) const {
    MUTT_TRY(checkSize(radius));
    MUTT_TRY_ASSIGN(const Simulation::Filter filter, simulation_->filter(options));
    return simulation_->overlap(center, circleProxy(radius), filter);
}

Result<std::vector<Handle<corgi::Component>>> PhysicsService::overlapPoint(Vec2 point, const Options& options) const {
    return overlapCircle(point, 0.0f, options);
}

Result<std::optional<Hit>> PhysicsService::castBox(Vec2 from, Vec2 to, Vec2 size, const Options& options) const {
    MUTT_TRY(checkSize(size.x, size.y));
    MUTT_TRY_ASSIGN(const Simulation::Filter filter, simulation_->filter(options));
    const b2ShapeProxy proxy = boxProxy(size);
    return first(simulation_->cast(from, to, &proxy, filter, true));
}

Result<std::optional<Hit>> PhysicsService::castCircle(Vec2 from, Vec2 to, float radius, const Options& options) const {
    MUTT_TRY(checkSize(radius));
    MUTT_TRY_ASSIGN(const Simulation::Filter filter, simulation_->filter(options));
    const b2ShapeProxy proxy = circleProxy(radius);
    return first(simulation_->cast(from, to, &proxy, filter, true));
}

}  // namespace mutt::boxer
