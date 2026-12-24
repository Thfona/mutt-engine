#include "mutt/dalmatian/text.h"

#include <algorithm>
#include <cmath>

#include "text_fonts.h"

namespace mutt::dalmatian {
namespace {

// Line breaks are chosen at this height of a line in pixels, so that they are the same at every size on the screen.
constexpr float referenceHeight = 64.0f;

struct DestroyText {
    void operator()(TTF_Text* text) const { TTF_DestroyText(text); }
};

// Without characters that only control a device.
std::string printable(std::string_view text) {
    std::string result;
    result.reserve(text.size());
    for (const char c : text) {
        if (c == '\t') {
            result += "    ";
        } else if (c == '\n' || (static_cast<unsigned char>(c) >= 0x20 && c != 0x7F)) {
            result += c;
        }
    }
    return result;
}

std::string_view withoutEndSpaces(std::string_view line) {
    const auto last = line.find_last_not_of(' ');
    return line.substr(0, last == std::string_view::npos ? 0 : last + 1);
}

// Text without line breaks of its own.
std::vector<std::string_view> wrap(TTF_Font* font, std::string_view paragraph, int width) {
    const std::unique_ptr<TTF_Text, DestroyText> text(TTF_CreateText(nullptr, font, paragraph.data(), paragraph.size()));
    if (!text || !TTF_SetTextWrapWidth(text.get(), width) || !TTF_UpdateText(text.get())) {
        return {paragraph};
    }
    std::vector<std::string_view> lines;
    for (int i = 0; i < text->num_lines; ++i) {
        TTF_SubString part;
        if (!TTF_GetTextSubStringForLine(text.get(), i, &part)) {
            return {paragraph};
        }
        lines.push_back(withoutEndSpaces(
            paragraph.substr(static_cast<std::size_t>(part.offset), static_cast<std::size_t>(part.length))));
    }
    return lines.empty() ? std::vector{paragraph} : lines;
}

}  // namespace

void TextBlock::setText(std::string text) {
    if (text != text_) {
        text_ = std::move(text);
        changed_ = true;
    }
}

void TextBlock::setWrapWidth(float width) {
    if (width != wrapWidth_) {
        wrapWidth_ = width;
        changed_ = true;
    }
}

void TextBlock::layOut(TextFonts& fonts) {
    const Font& font = fonts.fontFor(font_);
    if (!changed_ && usedFont_ == font.id() && generation_ == fonts.generation_) {
        return;
    }
    changed_ = false;
    usedFont_ = font.id();
    generation_ = fonts.generation_;
    lines_.clear();
    width_ = std::max(wrapWidth_, 0.0f);
    for (Glyphs& glyphs : glyphs_) {
        glyphs = {};
    }
    const std::string text = printable(text_);
    if (text.empty()) {
        return;
    }
    const auto size = fonts.open(font, referenceHeight);
    if (!size) {
        return;
    }
    fonts.reportMissing(*size, text);
    const int wrapPixels = wrapWidth_ > 0.0f ? static_cast<int>(std::clamp(std::round(wrapWidth_ * size->lineHeight),
                                                                           1.0f, 1e6f))
                                             : 0;
    std::string_view rest = text;
    while (true) {
        const auto end = rest.find('\n');
        const std::string_view paragraph = rest.substr(0, end);
        if (wrapPixels == 0 || paragraph.empty()) {
            lines_.push_back({std::string(paragraph)});
        } else {
            for (const std::string_view line : wrap(size->main.get(), paragraph, wrapPixels)) {
                lines_.push_back({std::string(line)});
            }
        }
        if (end == std::string_view::npos) {
            break;
        }
        rest.remove_prefix(end + 1);
    }
    for (Line& line : lines_) {
        line.width = size->width(line.text) / size->lineHeight;
        if (wrapPixels == 0) {
            width_ = std::max(width_, line.width);
        }
    }
}

Vec2 TextBlock::size(TextFonts& fonts) {
    layOut(fonts);
    return {width_, static_cast<float>(lines_.size())};
}

std::vector<std::string> TextBlock::lines(TextFonts& fonts) {
    layOut(fonts);
    std::vector<std::string> result;
    for (const Line& line : lines_) {
        result.push_back(line.text);
    }
    return result;
}

std::vector<TextBlock::Stop> TextBlock::stops(TextFonts& fonts, float linePixels) {
    const auto size = fonts.open(fonts.fontFor(font_), TextFonts::glyphLineHeight(linePixels));
    if (!size) {
        return {{}, {text_.size(), 0.0f}};
    }
    auto result = size->stops(text_);
    for (Stop& stop : result) {
        stop.x /= size->lineHeight;
    }
    return result;
}

const std::vector<TextBlock::Quad>& TextBlock::glyphsFor(const std::shared_ptr<TextFonts::Size>& size) {
    for (std::size_t i = 0; i < glyphs_.size(); ++i) {
        if (glyphs_[i].size.lock() == size) {
            oldest_ = (i + 1) % glyphs_.size();
            return glyphs_[i].quads;
        }
    }
    Glyphs& glyphs = glyphs_[oldest_];
    oldest_ = (oldest_ + 1) % glyphs_.size();
    glyphs.size = size;
    glyphs.quads.clear();
    const float pixel = 1.0f / size->lineHeight;
    for (std::size_t i = 0; i < lines_.size(); ++i) {
        for (const auto& placed : size->shape(lines_[i].text)) {
            const auto glyph = size->glyph(placed);
            if (glyph.texture != TextureId::None) {
                // One pixel of each side is a border.
                const Rect box{static_cast<float>(placed.x - 1), size->baseline + static_cast<float>(placed.y - 1),
                               static_cast<float>(glyph.size.width), static_cast<float>(glyph.size.height)};
                glyphs.quads.push_back({glyph.texture, i,
                                        {box.x * pixel, box.y * pixel, box.width * pixel, box.height * pixel},
                                        glyph.area});
            }
        }
    }
    return glyphs.quads;
}

void TextBlock::add(TextFonts& fonts, const Placement& placement, RenderList& list) {
    layOut(fonts);
    if (lines_.empty() || !(placement.linePixels > 0.0f)) {
        return;
    }
    const auto size = fonts.open(fonts.fontFor(font_), TextFonts::glyphLineHeight(placement.linePixels));
    if (!size) {
        return;
    }
    const float share = placement.align == TextAlign::Left ? 0.0f : placement.align == TextAlign::Center ? 0.5f : 1.0f;
    const auto top = static_cast<float>(lines_.size());
    const std::uint32_t tint = placement.color.toRgba8();
    const Affine2& matrix = placement.matrix;
    TextureId texture = TextureId::None;
    sprites_.clear();
    const auto flush = [&] {
        Material material = placement.material;
        material.texture = texture;
        material.filter = size->filter;
        list.add(placement.key, material, sprites_);
        sprites_.clear();
    };
    for (const Quad& quad : glyphsFor(size)) {
        if (quad.texture != texture) {
            flush();
            texture = quad.texture;
        }
        // Whole pixels, so that a line is as sharp in the middle as it is on the left.
        const float start = std::round((width_ - lines_[quad.line].width) * share * size->lineHeight) / size->lineHeight;
        const float left = start + quad.box.x;
        // Which part of the glyph is visible, from 0 to 1.
        float from = 0.0f;
        float to = 1.0f;
        if (placement.visible) {
            from = std::clamp((placement.visible->first - left) / quad.box.width, 0.0f, 1.0f);
            to = std::clamp((placement.visible->second - left) / quad.box.width, 0.0f, 1.0f);
            if (to <= from) {
                continue;
            }
        }
        const Vec2 corner{left + quad.box.width * from,
                          top - static_cast<float>(quad.line) - quad.box.y - quad.box.height};
        sprites_.push_back({matrix.xAxis * (quad.box.width * (to - from)), matrix.yAxis * quad.box.height,
                            matrix.transformPoint(corner), quad.area.x + quad.area.width * from, quad.area.y,
                            quad.area.x + quad.area.width * to, quad.area.y + quad.area.height, tint});
    }
    flush();
}

}  // namespace mutt::dalmatian
