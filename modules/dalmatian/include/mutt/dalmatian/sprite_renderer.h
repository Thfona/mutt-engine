#pragma once

#include <optional>
#include <string>
#include <utility>

#include "mutt/corgi/component.h"
#include "mutt/dalmatian/material.h"
#include "mutt/dalmatian/texture.h"
#include "mutt/labrador/asset.h"

namespace mutt::dalmatian {

class RenderingService;

// A layer of the project file and an order within it. Looking up the name once is enough, because the list of layers
// does not change while a game runs.
class LayerName {
public:
    const std::string& name() const { return name_; }
    void set(std::string name) {
        name_ = std::move(name);
        index_ = -1;
    }

private:
    friend class RenderingService;
    std::string name_ = "default";
    mutable int index_ = -1;
    mutable int settingsVersion_ = 0;  // that the index belongs to
};

// Draws an image, or a part of it, at the position of its object. See docs/specs/dalmatian.md §2.
class SpriteRenderer final : public corgi::Component {
public:
    const labrador::AssetRef<Texture>& sprite() const { return sprite_; }
    void setSprite(labrador::AssetRef<Texture> sprite) { sprite_ = std::move(sprite); }
    // In pixels from the top left. Empty means the whole image.
    const std::optional<Rect>& region() const { return region_; }
    void setRegion(std::optional<Rect> region) { region_ = region; }
    Color tint() const { return tint_; }
    void setTint(Color tint) { tint_ = tint; }
    // Mirrors the picture within its rectangle.
    bool flipX() const { return flipX_; }
    void setFlipX(bool flip) { flipX_ = flip; }
    bool flipY() const { return flipY_; }
    void setFlipY(bool flip) { flipY_ = flip; }
    // The point of the sprite that is at the position of the object. [0, 0] is the bottom left.
    Vec2 pivot() const { return pivot_; }
    void setPivot(Vec2 pivot) { pivot_ = pivot; }
    const std::string& layer() const { return layer_.name(); }
    void setLayer(std::string layer) { layer_.set(std::move(layer)); }
    int order() const { return order_; }
    void setOrder(int order) { order_ = order; }
    // From the position of the object to its foot, for layers that are sorted by height. In the space of the object.
    Vec2 sortOffset() const { return sortOffset_; }
    void setSortOffset(Vec2 offset) { sortOffset_ = offset; }
    // Draws with the shader of a game in place of the engine's own.
    const labrador::AssetRef<MaterialAsset>& material() const { return material_.asset(); }
    void setMaterial(labrador::AssetRef<MaterialAsset> material) { material_.setAsset(std::move(material)); }
    // Changes a value of the material for this component only.
    Result<void> setValue(const std::string& name, const collie::Var& value) { return material_.setValue(name, value); }
    void clearValues() { material_.clearValues(); }
    const MaterialChoice& materialChoice() const { return material_; }

    const LayerName& layerName() const { return layer_; }
    // The region in use. Empty size without a sprite.
    Rect usedRegion() const;
    // In the space of the object.
    Rect localBounds(float pixelsPerUnit) const;

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::None; }

private:
    labrador::AssetRef<Texture> sprite_;
    std::optional<Rect> region_;
    Color tint_;
    bool flipX_ = false;
    bool flipY_ = false;
    Vec2 pivot_{0.5f, 0.5f};
    LayerName layer_;
    int order_ = 0;
    Vec2 sortOffset_;
    MaterialChoice material_;
};

}  // namespace mutt::dalmatian
