#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "mutt/dalmatian/font.h"
#include "mutt/dalmatian/render_list.h"

// Text for anything that draws. See docs/specs/dalmatian.md §7.3. The unit of length in this file is the height of a line.

namespace mutt::dalmatian {

enum class TextAlign : std::uint8_t { Left, Center, Right };

// Opens fonts at the sizes in use, and keeps their glyphs on the GPU. One is shared by every world.
class TextFonts {
public:
    static constexpr double secondsUntilClosed = 10.0;

    static Result<std::unique_ptr<TextFonts>> create(GpuDevice& gpu, std::shared_ptr<FontLibrary> library);
    ~TextFonts();
    TextFonts(const TextFonts&) = delete;
    TextFonts& operator=(const TextFonts&) = delete;

    // From the project file. The first is for text without a font. All are used for characters that other fonts lack.
    void setDefaults(labrador::AssetRef<Font> font, std::vector<labrador::AssetRef<Font>> fallbacks);
    // A small Latin font that is part of the engine.
    const Font& engineFont() const { return *engineFont_; }

    // Closes sizes that were not used for some time. Called whenever a world is drawn.
    void closeUnused();
    // In seconds. For tests, in place of the real time.
    void setClock(std::function<double()> clock) { clock_ = std::move(clock); }
    std::size_t openSizes() const { return sizes_.size(); }

    // The height of a line in pixels for which glyphs are made, when it covers this many on the screen. There are few of
    // them, so that zooming does not make new glyphs in every frame.
    static float glyphLineHeight(float pixels);

private:
    friend class TextBlock;
    struct Size;

    TextFonts(GpuDevice& gpu, std::shared_ptr<FontLibrary> library);
    const Font& fontFor(const labrador::AssetRef<Font>& font) const;
    // The font at a line height in pixels, with its fallbacks. Fonts with a pixel size of their own ignore the height.
    // Empty if it cannot be opened, which is logged.
    std::shared_ptr<Size> open(const Font& font, float lineHeight);
    void reportMissing(const Size& size, std::string_view text);

    GpuDevice& gpu_;
    std::shared_ptr<FontLibrary> library_;
    std::unique_ptr<Font> engineFont_;
    labrador::AssetRef<Font> default_;
    std::vector<labrador::AssetRef<Font>> fallbacks_;
    std::vector<std::uint64_t> currentDefaults_;  // only used in closeUnused, which runs in every frame
    std::vector<std::uint64_t> usedDefaults_;
    // By font and line height.
    std::map<std::pair<std::uint64_t, int>, std::shared_ptr<Size>> sizes_;
    // Changes when the defaults do, because text can then have other glyphs.
    int generation_ = 0;
    std::unordered_set<std::uint32_t> reported_;
    std::function<double()> clock_;
    double now_ = 0.0;
};

// Some text that is laid out once, and again only when its content, font, or width changes.
class TextBlock {
public:
    const std::string& text() const { return text_; }
    void setText(std::string text);
    const labrador::AssetRef<Font>& font() const { return font_; }
    void setFont(labrador::AssetRef<Font> font) { font_ = std::move(font); }
    // Lines are broken to fit. 0 means only where the text says so.
    float wrapWidth() const { return wrapWidth_; }
    void setWrapWidth(float width);

    // The box of the text. As wide as the wrap width, or the longest line without one.
    Vec2 size(TextFonts& fonts);
    std::vector<std::string> lines(TextFonts& fonts);

    // A place where a caret can be.
    struct Stop {
        std::size_t offset = 0;  // in bytes of the text
        float x = 0.0f;          // from the start of the line
    };
    // Those of a text of one line, from its start to its end. They are between visible characters, so an accent is never
    // cut off its letter. The number is the height of a line on the screen in pixels, for which the places are exact.
    std::vector<Stop> stops(TextFonts& fonts, float linePixels);

    struct Placement {
        SortKey key;
        // From the box, with its origin at the bottom left and Y up.
        Affine2 matrix;
        TextAlign align = TextAlign::Left;
        Color color = Color::white();
        // Pixels that a line covers on the screen.
        float linePixels = 0.0f;
        // How the glyphs are drawn. The texture and its filter are those of the glyphs.
        Material material{};
        // The part between these is visible, from the left of the box.
        std::optional<std::pair<float, float>> visible{};
    };
    void add(TextFonts& fonts, const Placement& placement, RenderList& list);

private:
    struct Line {
        std::string text;
        float width = 0.0f;
    };
    struct Quad {
        TextureId texture = TextureId::None;
        std::size_t line = 0;
        Rect box;   // from the start of the line and the top of it, with Y down
        Rect area;  // of the texture, from 0 to 1
    };
    // The glyphs for one size.
    struct Glyphs {
        std::weak_ptr<TextFonts::Size> size;
        std::vector<Quad> quads;
    };

    void layOut(TextFonts& fonts);
    const std::vector<Quad>& glyphsFor(const std::shared_ptr<TextFonts::Size>& size);

    std::string text_;
    labrador::AssetRef<Font> font_;
    float wrapWidth_ = 0.0f;

    bool changed_ = true;
    std::uint64_t usedFont_ = 0;
    int generation_ = 0;
    std::vector<Line> lines_;
    float width_ = 0.0f;
    // Two, because the editor shows a world in two views.
    std::array<Glyphs, 2> glyphs_;
    std::size_t oldest_ = 0;
    std::vector<SpriteInstance> sprites_;
};

}  // namespace mutt::dalmatian
