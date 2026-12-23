#pragma once

#include <cstdint>
#include <optional>

#include "mutt/basenji/math.h"
#include "mutt/newfoundland/platform.h"

// How a game fits the shape of the window. See docs/specs/dalmatian.md §7.5.

namespace mutt::dalmatian {

enum class ResolutionMode : std::uint8_t { Expand, Letterbox, Integer };

// The "resolution" entry of the project file.
struct Resolution {
    Vec2 size{1280.0f, 720.0f};
    ResolutionMode mode = ResolutionMode::Expand;
    Color barColor = Color::black();
};

// Where the picture of the game is in the window in one frame.
struct ScreenLayout {
    newfoundland::PixelSize window;
    // The size at which the game is drawn. In integer mode, it is then enlarged to cover the area.
    newfoundland::PixelSize picture;
    // In pixels of the window from its top left, with Y down.
    Rect area;
    // How much of the world is shown vertically, compared with the height of the camera.
    float heightScale = 1.0f;
    // World units per pixel of the picture at a zoom of 1, in integer mode only.
    std::optional<float> pixelUnits{};

    bool hasBars() const {
        return area != Rect{0, 0, static_cast<float>(window.width), static_cast<float>(window.height)};
    }
    // Between pixels of the window and of the picture.
    Vec2 toPicture(Vec2 point) const;
    Vec2 toWindow(Vec2 point) const;
};

// Without a resolution, the picture covers the window, and cameras show their height.
ScreenLayout layoutFor(const std::optional<Resolution>& resolution, newfoundland::PixelSize window,
                       float pixelsPerUnit);

}  // namespace mutt::dalmatian
