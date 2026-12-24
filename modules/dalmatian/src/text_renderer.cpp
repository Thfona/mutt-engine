#include "mutt/dalmatian/text_renderer.h"

#include <algorithm>

namespace mutt::dalmatian {

void TextRenderer::setSize(float size) {
    size_ = size;
    block_.setWrapWidth(wrapWidth_ / size_);
}

void TextRenderer::setWrapWidth(float width) {
    wrapWidth_ = width;
    block_.setWrapWidth(wrapWidth_ / size_);
}

Rect TextRenderer::localBounds(TextFonts& fonts) {
    const Vec2 box = block_.size(fonts) * size_;
    return {-pivot_.x * box.x, -pivot_.y * box.y, box.x, box.y};
}

void TextRenderer::draw(TextFonts& fonts, const Renderer2D& renderer, const SortKey& key, const Affine2& matrix,
                        float unitPixels, RenderList& list) {
    Material material;
    material_.apply(material, renderer);
    const float scale = std::max(length(matrix.xAxis), length(matrix.yAxis));
    block_.add(fonts,
               {.key = key,
                .matrix = matrix * Affine2{{size_, 0}, {0, size_}, localBounds(fonts).min()},
                .align = align_,
                .color = color_,
                .linePixels = size_ * scale * unitPixels,
                .material = material},
               list);
}

}  // namespace mutt::dalmatian
