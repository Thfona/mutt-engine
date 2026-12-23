#pragma once

#include "mutt/basenji/handle.h"
#include "mutt/basenji/math.h"
#include "mutt/collie/registry.h"
#include "mutt/corgi/world.h"
#include "mutt/dalmatian/rendering_service.h"

namespace mutt::dalmatian {

// What scripts know as Screen. Positions on the screen are pixels from the top left, with Y down.
class ScreenService final : public collie::Reflected {
public:
    ScreenService(corgi::World& world, const RenderingService& rendering) : world_(world), rendering_(rendering) {}

    // The camera in use, or an empty handle.
    Handle<corgi::Component> camera() const;
    Vec2 size() const;
    // The part of the window that shows the game, without the bars.
    Rect area() const;
    // These use the view of the last frame, which is what the player sees.
    Vec2 toWorld(Vec2 screen) const;
    Vec2 fromWorld(Vec2 world) const;

private:
    corgi::World& world_;
    const RenderingService& rendering_;
};

}  // namespace mutt::dalmatian
