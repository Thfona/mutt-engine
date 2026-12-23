#include "mutt/dalmatian/sprite_renderer.h"

namespace mutt::dalmatian {

Rect SpriteRenderer::usedRegion() const {
    if (region_) {
        return *region_;
    }
    const Texture* texture = sprite_.get();
    return texture ? Rect{0, 0, static_cast<float>(texture->size().width), static_cast<float>(texture->size().height)}
                   : Rect{};
}

Rect SpriteRenderer::localBounds(float pixelsPerUnit) const {
    const Vec2 size = usedRegion().size() / pixelsPerUnit;
    return {-pivot_.x * size.x, -pivot_.y * size.y, size.x, size.y};
}

}  // namespace mutt::dalmatian
