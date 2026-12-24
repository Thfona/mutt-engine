#pragma once

#include <cmath>
#include <compare>
#include <cstdint>
#include <span>
#include <vector>

#include "mutt/basenji/math.h"
#include "mutt/dalmatian/gpu_device.h"
#include "mutt/dalmatian/texture.h"

// Everything visible in one frame, as plain data. See docs/specs/dalmatian.md §1 and §3.

namespace mutt::dalmatian {

// The depth of a point in a layer that is sorted by height. Every item needs one that can be compared.
inline float depthAt(Vec2 point) { return std::isnan(point.y) ? 0.0f : -point.y; }

// The only place where drawing order is decided. Lower keys are drawn first.
struct SortKey {
    int layer = 0;
    int order = 0;
    // Only in a layer that is sorted by height. What is lower in the world has a higher depth.
    float depth = 0.0f;
    // The creation index of what is sorted as one item: a SortGroup, or the component itself. 0 in other layers.
    std::uint64_t item = 0;
    int orderInItem = 0;
    // The creation index of the component. It keeps the order of equal items stable.
    std::uint64_t creation = 0;
    friend auto operator<=>(const SortKey&, const SortKey&) = default;
};

// What the sprite shader reads for one sprite. The matrix moves a unit square, with its origin at the bottom left.
struct SpriteInstance {
    Vec2 xAxis;
    Vec2 yAxis;
    Vec2 position;
    // From 0 to 1, with Y down.
    float left = 0.0f;
    float top = 0.0f;
    float right = 1.0f;
    float bottom = 1.0f;
    std::uint32_t tint = 0xFFFFFFFF;
};
static_assert(sizeof(SpriteInstance) == 44);

// Items with the same material can share a draw call.
struct Material {
    TextureId texture = TextureId::None;
    Filter filter = Filter::Nearest;
    Wrap wrap = Wrap::Clamp;
    Blend blend = Blend::Alpha;
    // None is the engine's own sprite shader.
    ProgramId program = ProgramId::None;
    // What that program reads. Must exist until the list has been drawn. Only the same object is the same material.
    const ShaderUse* use = nullptr;
    friend bool operator==(const Material&, const Material&) = default;

    static Material of(const Texture& texture) { return {texture.place().texture, texture.filter(), texture.wrap()}; }
};

// A run of sprites that share one place in the drawing order.
struct RenderItem {
    SortKey key;
    Material material;
    std::uint32_t first = 0;
    std::uint32_t count = 0;
};

class RenderList {
public:
    void clear() {
        items_.clear();
        instances_.clear();
    }
    void add(const SortKey& key, const Material& material, std::span<const SpriteInstance> instances);
    void add(const SortKey& key, const Material& material, const SpriteInstance& instance) {
        add(key, material, {&instance, 1});
    }
    void sort();

    std::span<const RenderItem> items() const { return items_; }
    std::span<const SpriteInstance> instances() const { return instances_; }

private:
    std::vector<RenderItem> items_;
    std::vector<SpriteInstance> instances_;
};

// Makes an instance from a local rectangle in world units and a region of the image in pixels, with Y down. Unless the
// image repeats, the parts of a region outside it are left out. It must not be kept when the place of the texture changes.
SpriteInstance makeSprite(const Affine2& world, Rect local, Rect region, const Texture& texture, Color tint,
                          bool flipX = false, bool flipY = false);

}  // namespace mutt::dalmatian
