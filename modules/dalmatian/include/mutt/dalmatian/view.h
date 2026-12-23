#pragma once

#include "mutt/basenji/math.h"
#include "mutt/newfoundland/platform.h"

namespace mutt::dalmatian {

// What part of the world is shown. It does not need a Camera.
struct View {
    Vec2 position;
    // World units visible vertically. The width follows the shape of the target.
    float height = 10.0f;
    // Degrees, counterclockwise.
    float rotation = 0.0f;

    Vec2 size(newfoundland::PixelSize target) const;
    // The box around the visible area.
    Rect bounds(newfoundland::PixelSize target) const;
    // From the world to clip space, where the target reaches from -1 to 1 with Y up.
    Affine2 toClip(newfoundland::PixelSize target) const;

    // Screen positions are pixels from the top left, with Y down.
    Vec2 toWorld(Vec2 screen, newfoundland::PixelSize target) const;
    Vec2 toScreen(Vec2 world, newfoundland::PixelSize target) const;
};

}  // namespace mutt::dalmatian
