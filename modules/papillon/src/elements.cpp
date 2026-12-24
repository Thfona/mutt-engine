#include "mutt/papillon/elements.h"

#include <algorithm>
#include <cmath>

#include "field_edit.h"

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

// --- Text field ----------------------------------------------------------------------------------------------------

namespace {

constexpr std::string_view dot = "\xE2\x80\xA2";
// Between the text and the sides of the element, in heights of a line.
constexpr float sideGap = 0.25f;
constexpr float blinkSeconds = 0.5f;

float shareOf(dalmatian::TextAlign align) {
    return align == dalmatian::TextAlign::Left ? 0.0f : align == dalmatian::TextAlign::Center ? 0.5f : 1.0f;
}
// From the bottom.
float shareOf(VerticalAlign align) {
    return align == VerticalAlign::Bottom ? 0.0f : align == VerticalAlign::Middle ? 0.5f : 1.0f;
}

}  // namespace

void UITextField::setText(const std::string& text) { text_ = oneLine(text); }

std::vector<std::size_t> UITextField::stopsOf(dalmatian::TextFonts& fonts, const UIText& style,
                                              const std::string& text) const {
    dalmatian::TextBlock block;
    block.setFont(style.font());
    block.setText(text);
    std::vector<std::size_t> result;
    for (const auto& stop : block.stops(fonts, style.size())) {
        if (result.empty() || stop.offset > result.back()) {
            result.push_back(stop.offset);
        }
    }
    return result;
}

std::size_t UITextField::offsetAt(float x) const {
    const auto nearest =
        std::ranges::min_element(drawn_, {}, [x](const auto& stop) { return std::abs(stop.second - x); });
    return nearest != drawn_.end() ? std::min(nearest->first, text_.size()) : text_.size();
}

UITextField::CaretPlace UITextField::draw(const UIText& style, const FieldEdit* edit, const Drawing& drawing) {
    // What is shown is the text with the composition at the caret, or dots in place of it.
    const std::string composed = edit ? edit->composition.text : std::string();
    const std::size_t caret = edit ? std::min(edit->caret(), text_.size()) : 0;
    std::string shown = text_;
    if (!composed.empty()) {
        shown.insert(caret, composed);
    }
    const bool isEmpty = shown.empty();
    std::vector<std::size_t> hidden;  // where the characters behind the dots start
    if (password_ && !isEmpty) {
        hidden = stopsOf(drawing.fonts, style, shown);
        shown.clear();
        for (std::size_t i = 1; i < hidden.size(); ++i) {
            shown += dot;
        }
    }
    block_.setFont(style.font());
    block_.setText(isEmpty ? oneLine(placeholder_) : shown);
    block_.setWrapWidth(0.0f);

    const float size = style.size();
    const float scale = std::max(length(drawing.matrix.xAxis), length(drawing.matrix.yAxis));
    const auto stops = block_.stops(drawing.fonts, size * scale);
    const float width = stops.back().x * size;
    // The place of an offset in the text with the composition.
    const auto placeOf = [&](std::size_t offset) {
        if (isEmpty) {
            return 0.0f;
        }
        if (password_) {
            const auto index = static_cast<std::size_t>(std::ranges::lower_bound(hidden, offset) - hidden.begin());
            return stops[std::min(index, stops.size() - 1)].x * size;
        }
        const auto stop = std::ranges::lower_bound(stops, offset, {}, &dalmatian::TextBlock::Stop::offset);
        return (stop != stops.end() ? stop->x : stops.back().x) * size;
    };
    const float gap = std::min(sideGap * size, drawing.element.x * 0.5f);
    const float room = drawing.element.x - 2.0f * gap;
    const float caretAt = placeOf(caret + (edit ? edit->composition.start : 0));
    float start = 0.0f;
    if (width <= room) {
        scroll_ = 0.0f;
        start = (room - width) * shareOf(style.align());
    } else {
        // As far as needed for the caret.
        scroll_ = edit && !isEmpty ? std::clamp(scroll_, caretAt - room, caretAt) : 0.0f;
        scroll_ = std::clamp(scroll_, 0.0f, width - room);
        start = -scroll_;
    }

    const Vec2 corner{gap + start - drawing.element.x * 0.5f,
                      (drawing.element.y - size) * shareOf(style.verticalAlign()) - drawing.element.y * 0.5f};
    Affine2 place = drawing.matrix * Affine2{{size, 0}, {0, size}, corner};
    if (drawing.matrix.xAxis.y == 0.0f && drawing.matrix.yAxis.x == 0.0f) {
        // Whole pixels keep the letters sharp.
        place.translation = {std::round(place.translation.x), std::round(place.translation.y)};
    }
    drawn_.clear();
    for (std::size_t i = 0; i < stops.size() && !isEmpty; ++i) {
        const std::size_t offset = password_ ? hidden[std::min(i, hidden.size() - 1)] : stops[i].offset;
        drawn_.emplace_back(offset, corner.x + stops[i].x * size);
    }

    // In heights of a line, from the start of the text and the bottom of the line.
    const std::pair visible{-start / size, (room - start) / size};
    const auto box = [&](float left, float right, float bottom, float top, Color color, std::uint64_t number) {
        left = std::max(left, visible.first);
        right = std::min(right, visible.second);
        if (right <= left) {
            return;
        }
        dalmatian::Material material;
        material.texture = drawing.white;
        drawing.list.add({.creation = number}, material,
                         {.xAxis = place.xAxis * (right - left),
                          .yAxis = place.yAxis * (top - bottom),
                          .position = place.transformPoint({left, bottom}),
                          .tint = color.toRgba8()});
    };
    Color color = style.color();
    if (isEmpty) {
        color.a *= 0.5f;
    }
    dalmatian::TextBlock::Placement placement{.key = {.creation = drawing.number + 1},
                                              .matrix = place,
                                              .color = color,
                                              .linePixels = size * scale};
    if (width > room) {
        placement.visible = visible;
    }
    block_.add(drawing.fonts, placement, drawing.list);
    CaretPlace result{place.transformBounds({visible.first, 0.0f, room / size, 1.0f}), 0.0f};
    if (!edit) {
        return result;
    }

    const float pixel = scale > 0.0f ? 1.0f / (size * scale) : 0.0f;
    if (composed.empty()) {
        const auto [first, last] = edit->selection();
        if (first != last) {
            box(placeOf(first) / size, placeOf(last) / size, 0.0f, 1.0f, selectionColor_, drawing.number);
        }
    } else {
        box(placeOf(caret) / size, placeOf(caret + composed.size()) / size, 0.0f, std::max(0.04f, pixel), color,
            drawing.number + 2);
        const std::size_t chosen = caret + edit->composition.start;
        if (edit->composition.length > 0) {
            box(placeOf(chosen) / size, placeOf(chosen + edit->composition.length) / size, 0.0f, 1.0f, selectionColor_,
                drawing.number);
        }
    }
    const float x = caretAt / size;
    if (std::fmod(edit->sinceChange, 2.0f * blinkSeconds) < blinkSeconds) {
        const float thickness = std::max(0.06f, pixel);
        // At the end of a full field, it takes the place of the last pixels.
        const float left = std::min(x, visible.second - thickness);
        box(left, left + thickness, 0.05f, 0.95f, caretColor_, drawing.number + 2);
    }
    result.caret = (x - visible.first) * size * scale;
    return result;
}

}  // namespace mutt::papillon
