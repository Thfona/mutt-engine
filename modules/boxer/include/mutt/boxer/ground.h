#pragma once

#include <optional>
#include <span>

#include "mutt/basenji/handle.h"
#include "mutt/basenji/math.h"
#include "mutt/boxer/physics_service.h"
#include "mutt/corgi/world.h"

namespace mutt::boxer {

struct GroundOptions {
    // Things that are no ground, together with everything below them. The object itself never is.
    std::span<const Handle<corgi::GameObject>> ignored{};
    // Lands in place of an object without solid colliders, on every layer. In world coordinates.
    std::optional<Rect> picture{};
};

// How far an object has to move straight down, with everything below it, until it rests as it would in the game. This is
// slightly negative if it is a little too low. Empty if there is no ground. What the object is already inside of does
// not count. The shapes come from component properties, so this also works in a world that is only edited.
std::optional<float> distanceToGround(corgi::World& world, corgi::GameObject& object, const PhysicsSettings& settings,
                                      const GroundOptions& options = {});

}  // namespace mutt::boxer
