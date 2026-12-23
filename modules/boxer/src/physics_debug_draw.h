#pragma once

#include "mutt/corgi/world.h"

namespace mutt::boxer {

// Draws the "physics" channel. See docs/specs/boxer.md §6.
class PhysicsDebugDraw final : public corgi::System {
public:
    corgi::Phase phase() const override { return corgi::Phase::Render; }
    // Before the renderer, which reads the lines.
    int order() const override { return -100; }
    bool runsInEditMode() const override { return true; }
    void run(corgi::World& world, const corgi::FrameTime& time) override;
};

}  // namespace mutt::boxer
