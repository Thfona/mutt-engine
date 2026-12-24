#pragma once

#include <string>
#include <utility>

#include "mutt/corgi/component.h"
#include "mutt/dalmatian/sprite_renderer.h"
#include "mutt/dalmatian/text.h"

namespace mutt::dalmatian {

// Draws text at the position of its object. See docs/specs/dalmatian.md §7.3.
class TextRenderer final : public corgi::Component {
public:
    const std::string& text() const { return block_.text(); }
    void setText(std::string text) { block_.setText(std::move(text)); }
    // Empty means the default font of the project.
    const labrador::AssetRef<Font>& font() const { return block_.font(); }
    void setFont(labrador::AssetRef<Font> font) { block_.setFont(std::move(font)); }
    // The height of a line in world units.
    float size() const { return size_; }
    void setSize(float size);
    Color color() const { return color_; }
    void setColor(Color color) { color_ = color; }
    TextAlign align() const { return align_; }
    void setAlign(TextAlign align) { align_ = align; }
    // In world units. 0 means that lines are not broken to fit.
    float wrapWidth() const { return wrapWidth_; }
    void setWrapWidth(float width);
    // The point of the text that is at the position of the object. [0, 0] is the bottom left.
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
    // In the space of the object.
    Rect localBounds(TextFonts& fonts);
    // A world unit covers this many pixels on the screen.
    void draw(TextFonts& fonts, const Renderer2D& renderer, const SortKey& key, const Affine2& matrix, float unitPixels,
              RenderList& list);

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::None; }

private:
    TextBlock block_;
    float size_ = 1.0f;
    float wrapWidth_ = 0.0f;
    Color color_;
    TextAlign align_ = TextAlign::Center;
    Vec2 pivot_{0.5f, 0.5f};
    LayerName layer_;
    int order_ = 0;
    Vec2 sortOffset_;
    MaterialChoice material_;
};

}  // namespace mutt::dalmatian
