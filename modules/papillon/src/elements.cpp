#include "mutt/papillon/elements.h"

#include <algorithm>
#include <cmath>

namespace mutt::papillon {

void Canvas::setReferenceSize(Vec2 size) { referenceSize_ = {std::max(size.x, 1.0f), std::max(size.y, 1.0f)}; }

void UIText::setText(std::string text) {
    if (text != block_.text()) {
        block_.setText(std::move(text));
        usedSize_ = 0.0f;
    }
}

void UIText::setFont(labrador::AssetRef<dalmatian::Font> font) {
    block_.setFont(std::move(font));
    usedSize_ = 0.0f;
}

void UIText::setSize(float size) {
    size_ = size;
    usedSize_ = 0.0f;
}

void UIText::setWrap(bool wrap) {
    wrap_ = wrap;
    usedSize_ = 0.0f;
}

void UIText::setOverflow(TextOverflow overflow) {
    overflow_ = overflow;
    usedSize_ = 0.0f;
}

bool UIText::fits(dalmatian::TextFonts& fonts, Vec2 element, float size) {
    block_.setWrapWidth(wrap_ ? element.x / size : 0.0f);
    const Vec2 box = block_.size(fonts) * size;
    // Widths of glyphs are rounded.
    constexpr float tolerance = 1.001f;
    return box.x <= element.x * tolerance && box.y <= element.y * tolerance;
}

float UIText::usedSize(dalmatian::TextFonts& fonts, Vec2 element) {
    if (usedSize_ > 0.0f && usedFor_ == element && usedFont_ == font().get()) {
        return usedSize_;
    }
    usedFor_ = element;
    usedFont_ = font().get();
    usedSize_ = size_;
    if (!fits(fonts, element, size_) && overflow_ == TextOverflow::Shrink) {
        // The largest size that fits, in steps of a 64th.
        constexpr int steps = 64;
        int low = 1;
        int high = steps;
        while (high - low > 1) {
            const int middle = (low + high) / 2;
            (fits(fonts, element, size_ * static_cast<float>(middle) / steps) ? low : high) = middle;
        }
        usedSize_ = size_ * static_cast<float>(low) / steps;
        fits(fonts, element, usedSize_);
    }
    return usedSize_;
}

void UIText::draw(dalmatian::TextFonts& fonts, const dalmatian::SortKey& key, const Affine2& matrix, Vec2 element,
                  dalmatian::RenderList& list) {
    if (text().empty()) {
        return;
    }
    const float size = usedSize(fonts, element);
    const Vec2 box = block_.size(fonts) * size;
    const Vec2 room = element - box;
    const float x = align_ == dalmatian::TextAlign::Left ? 0.0f : align_ == dalmatian::TextAlign::Center ? 0.5f : 1.0f;
    const float y = verticalAlign_ == VerticalAlign::Bottom ? 0.0f : verticalAlign_ == VerticalAlign::Middle ? 0.5f : 1.0f;
    Affine2 place = matrix * Affine2{{size, 0}, {0, size}, {room.x * x - element.x * 0.5f, room.y * y - element.y * 0.5f}};
    if (matrix.xAxis.y == 0.0f && matrix.yAxis.x == 0.0f) {
        // Whole pixels keep the letters sharp.
        place.translation = {std::round(place.translation.x), std::round(place.translation.y)};
    }
    const float scale = std::max(length(matrix.xAxis), length(matrix.yAxis));
    block_.add(fonts, {.key = key, .matrix = place, .align = align_, .color = color_, .linePixels = size * scale}, list);
}

}  // namespace mutt::papillon
