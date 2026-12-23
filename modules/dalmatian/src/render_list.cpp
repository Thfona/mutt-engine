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

namespace {

// Cuts a region down to an image along one axis, and the drawn rectangle by the same share.
void crop(float& start, float& length, float image, float& localStart, float& localLength, bool sameDirection) {
    float first = -start / length;
    float last = (image - start) / length;
    if (first > last) {
        std::swap(first, last);
    }
    if (first <= 0.0f && last >= 1.0f) {
        return;
    }
    // Written so that an empty region gives nothing.
    if (!(first < 1.0f && last > 0.0f)) {
        length = 0.0f;
        localLength = 0.0f;
        return;
    }
    first = std::max(first, 0.0f);
    last = std::min(last, 1.0f);
    start += first * length;
    length *= last - first;
    localStart += (sameDirection ? first : 1.0f - last) * localLength;
    localLength *= last - first;
}

}  // namespace

SpriteInstance makeSprite(const Affine2& world, Rect local, Rect region, const Texture& texture, Color tint,
                          bool flipX, bool flipY) {
    if (texture.wrap() == Wrap::Clamp) {
        crop(region.x, region.width, static_cast<float>(texture.size().width), local.x, local.width, !flipX);
        crop(region.y, region.height, static_cast<float>(texture.size().height), local.y, local.height, flipY);
    }
    const Rect area = texture.textureArea(region);
    SpriteInstance sprite{world.xAxis * local.width,
                          world.yAxis * local.height,
                          world.transformPoint(local.min()),
                          area.x,
                          area.y,
                          area.x + area.width,
                          area.y + area.height,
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
