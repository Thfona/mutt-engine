#pragma once

#include <vector>

#include "mutt/beagle/debug_draw.h"
#include "mutt/corgi/world.h"

namespace mutt::boxer {

// The outlines of every active collider and character controller in world coordinates, coloured by how they move. They
// come from component properties, so this also works in a world that is only edited. alpha is the position between the
// last two fixed steps.
std::vector<beagle::DebugDraw::Line> colliderOutlines(corgi::World& world, float alpha = 1.0f);

}  // namespace mutt::boxer
