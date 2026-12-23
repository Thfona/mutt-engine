#include "mutt/dalmatian/resolution.h"

#include <algorithm>
#include <cmath>

namespace mutt::dalmatian {

using newfoundland::PixelSize;

Vec2 ScreenLayout::toPicture(Vec2 point) const {
    return {(point.x - area.x) * static_cast<float>(picture.width) / area.width,
            (point.y - area.y) * static_cast<float>(picture.height) / area.height};
}

Vec2 ScreenLayout::toWindow(Vec2 point) const {
    return {area.x + point.x * area.width / static_cast<float>(picture.width),
            area.y + point.y * area.height / static_cast<float>(picture.height)};
}

ScreenLayout layoutFor(const std::optional<Resolution>& resolution, PixelSize window, float pixelsPerUnit) {
    window = {std::max(window.width, 1), std::max(window.height, 1)};
    const Vec2 whole{static_cast<float>(window.width), static_cast<float>(window.height)};
    ScreenLayout layout{.window = window, .picture = window, .area = {0, 0, whole.x, whole.y}};
    if (!resolution) {
        return layout;
    }
    const Vec2 size = resolution->size;
    if (resolution->mode == ResolutionMode::Expand) {
        // A narrow window shows the full reference width, and more height.
        layout.heightScale = std::max(1.0f, (size.x / size.y) / (whole.x / whole.y));
        return layout;
    }
    // The largest area with the shape of the reference, on whole pixels.
    float scale = std::min(whole.x / size.x, whole.y / size.y);
    if (resolution->mode == ResolutionMode::Integer) {
        layout.picture = {static_cast<int>(size.x), static_cast<int>(size.y)};
        layout.pixelUnits = 1.0f / pixelsPerUnit;
        scale = scale >= 1.0f ? std::floor(scale) : scale;
    }
    const Vec2 shown{std::clamp(std::round(size.x * scale), 1.0f, whole.x),
                     std::clamp(std::round(size.y * scale), 1.0f, whole.y)};
    layout.area = {std::floor((whole.x - shown.x) / 2), std::floor((whole.y - shown.y) / 2), shown.x, shown.y};
    if (resolution->mode == ResolutionMode::Letterbox) {
        layout.picture = {static_cast<int>(shown.x), static_cast<int>(shown.y)};
    }
    return layout;
}

}  // namespace mutt::dalmatian
