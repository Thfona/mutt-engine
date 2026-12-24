#pragma once

#include <unordered_map>

#include "font_library.h"
#include "mutt/dalmatian/text.h"
#include "mutt/dalmatian/texture_packer.h"

namespace mutt::dalmatian {

// A font at one size, with everything that fills its gaps.
struct TextFonts::Size {
    struct Glyph {
        TextureId texture = TextureId::None;  // None if there is nothing to draw
        PixelSize size{};
        Rect area{};  // of the texture, from 0 to 1
    };
    // In pixels. From the start of the line, and from the baseline, with Y down.
    struct PlacedGlyph {
        TTF_Font* font = nullptr;
        std::uint32_t index = 0;
        int x = 0;
        int y = 0;
    };

    explicit Size(GpuDevice& device) : gpu(device) {}
    ~Size();
    Size(const Size&) = delete;
    Size& operator=(const Size&) = delete;

    float width(std::string_view line) const;
    // Where visible characters start, and the end of the line. The places are in pixels.
    std::vector<TextBlock::Stop> stops(std::string_view line) const;
    std::vector<PlacedGlyph> shape(std::string_view line);
    // Draws it first if that has not happened yet.
    Glyph glyph(const PlacedGlyph& placed);

    GpuDevice& gpu;
    std::shared_ptr<FontLibrary> library;
    // What the open fonts read from.
    std::vector<std::shared_ptr<const Font::Bytes>> bytes;
    // The fallbacks close first.
    OpenFont main;
    std::vector<OpenFont> fallbacks;
    Filter filter = Filter::Linear;
    float lineHeight = 0.0f;  // in pixels
    float baseline = 0.0f;    // in pixels from the top of a line
    double lastUsed = 0.0;

private:
    struct Page {
        TextureId texture = TextureId::None;
        int side = 0;
        Skyline free;
    };
    struct GlyphHash {
        std::size_t operator()(const std::pair<TTF_Font*, std::uint32_t>& key) const {
            return std::hash<TTF_Font*>()(key.first) ^ (std::size_t{key.second} * 0x9E3779B97F4A7C15ull);
        }
    };
    Result<Glyph> draw(TTF_Font* font, std::uint32_t index);

    std::vector<Page> pages_;
    std::unordered_map<std::pair<TTF_Font*, std::uint32_t>, Glyph, GlyphHash> glyphs_;
};

}  // namespace mutt::dalmatian
