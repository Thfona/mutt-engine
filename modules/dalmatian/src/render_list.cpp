#include "mutt/dalmatian/render_list.h"

#include <algorithm>
#include <utility>

namespace mutt::dalmatian {

void RenderList::add(const SortKey& key, const Material& material, std::span<const SpriteInstance> instances) {
    if (instances.empty()) {
        return;
    }
    items_.push_back({key, material, static_cast<std::uint32_t>(instances_.size()),
                      static_cast<std::uint32_t>(instances.size())});
    instances_.insert(instances_.end(), instances.begin(), instances.end());
}

void RenderList::sort() {
    // Stable, so that several items of one component keep the order in which they were added.
    if (!std::ranges::is_sorted(items_, {}, &RenderItem::key)) {
        std::ranges::stable_sort(items_, {}, &RenderItem::key);
    }
}

SpriteInstance makeSprite(const Affine2& world, const Rect& local, const Rect& region, PixelSize texture, Color tint,
                          bool flipX, bool flipY) {
    const auto width = static_cast<float>(texture.width);
    const auto height = static_cast<float>(texture.height);
    SpriteInstance sprite{world.xAxis * local.width,
                          world.yAxis * local.height,
                          world.transformPoint(local.min()),
                          region.x / width,
                          region.y / height,
                          (region.x + region.width) / width,
                          (region.y + region.height) / height,
                          tint.toRgba8()};
    if (flipX) {
        std::swap(sprite.left, sprite.right);
    }
    if (flipY) {
        std::swap(sprite.top, sprite.bottom);
    }
    return sprite;
}

}  // namespace mutt::dalmatian
