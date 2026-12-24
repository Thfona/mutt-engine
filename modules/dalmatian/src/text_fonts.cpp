#include "text_fonts.h"

#include <SDL3_ttf/SDL_textengine.h>

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <format>
#include <optional>

#include "engine_font.h"
#include "mutt/beagle/log.h"

namespace mutt::dalmatian {
namespace {

constexpr float largestLine = 512.0f;

struct DestroyText {
    void operator()(TTF_Text* text) const { TTF_DestroyText(text); }
};
struct DestroySurface {
    void operator()(SDL_Surface* surface) const { SDL_DestroySurface(surface); }
};

// The glyph on a transparent border of one pixel, so that its edges stay smooth when it is scaled or turned.
Image withBorder(const SDL_Surface& surface, bool hasColor) {
    Image image{{surface.w + 2, surface.h + 2}, {}};
    image.pixels.resize(static_cast<std::size_t>(image.size.width) * static_cast<std::size_t>(image.size.height) * 4);
    for (int y = 0; y < surface.h; ++y) {
        const auto* row = static_cast<const std::byte*>(surface.pixels) + static_cast<std::ptrdiff_t>(y) * surface.pitch;
        std::byte* target = &image.pixels[(static_cast<std::size_t>(y + 1) * static_cast<std::size_t>(image.size.width) + 1) * 4];
        for (int x = 0; x < surface.w; ++x, row += 4, target += 4) {
            // BGRA in memory, with premultiplied RGBA as the result.
            const auto alpha = std::to_integer<unsigned>(row[3]);
            for (int channel = 0; channel < 3; ++channel) {
                const auto value = hasColor ? std::to_integer<unsigned>(row[2 - channel]) : 255u;
                target[channel] = static_cast<std::byte>((value * alpha + 127) / 255);
            }
            target[3] = row[3];
        }
    }
    return image;
}

bool isInvisible(Uint32 c) {
    return c <= 0x20 || c == 0x7F || c == 0xA0 || (c >= 0x2000 && c <= 0x200F) || (c >= 0x2028 && c <= 0x202F) ||
           (c >= 0x205F && c <= 0x206F) || c == 0x3000 || (c >= 0xFE00 && c <= 0xFE0F) || c == 0xFEFF;
}

// Of Latin, Greek, and Cyrillic, without marks that belong to the letter before.
bool isPlainLetter(Uint32 c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= 0xC0 && c < 0x250) || (c >= 0x370 && c < 0x483) ||
           (c >= 0x48A && c < 0x530) || (c >= 0x1E00 && c < 0x2000);
}

// Where the visible characters of a glyph start. Several letters can be one glyph, such as fi.
std::vector<std::size_t> charactersOf(std::string_view glyph) {
    std::vector<std::size_t> starts;
    const char* position = glyph.data();
    std::size_t left = glyph.size();
    while (left > 0) {
        const std::size_t start = glyph.size() - left;
        if (!isPlainLetter(SDL_StepUTF8(&position, &left))) {
            return {0};
        }
        starts.push_back(start);
    }
    return starts;
}

double secondsNow() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

}  // namespace

// --- Size --------------------------------------------------------------------------------------------------------

TextFonts::Size::~Size() {
    for (const Page& page : pages_) {
        gpu.destroyTexture(page.texture);
    }
}

float TextFonts::Size::width(std::string_view line) const {
    int width = 0;
    // Without this check, a length of 0 would stand for all of the text behind it.
    return !line.empty() && TTF_GetStringSize(main.get(), line.data(), line.size(), &width, nullptr)
               ? static_cast<float>(width)
               : 0.0f;
}

std::vector<TextBlock::Stop> TextFonts::Size::stops(std::string_view line) const {
    std::vector<TextBlock::Stop> stops{{}};
    if (line.empty()) {
        return stops;
    }
    const std::unique_ptr<TTF_Text, DestroyText> text(TTF_CreateText(nullptr, main.get(), line.data(), line.size()));
    TTF_SubString part;
    for (std::size_t offset = 0; offset < line.size();) {
        if (!text || !TTF_GetTextSubString(text.get(), static_cast<int>(offset), &part) || part.length <= 0) {
            break;
        }
        const auto start = static_cast<std::size_t>(part.offset);
        const std::size_t end = std::min(start + static_cast<std::size_t>(part.length), line.size());
        const auto left = static_cast<float>(part.rect.x);
        if (end <= offset) {
            break;
        }
        const auto characters = charactersOf(line.substr(start, end - start));
        const float each = static_cast<float>(part.rect.w) / static_cast<float>(characters.size());
        for (std::size_t i = 0; i < characters.size(); ++i) {
            if (start + characters[i] > 0) {
                stops.push_back({start + characters[i], left + each * static_cast<float>(i)});
            }
        }
        offset = end;
    }
    stops.push_back({line.size(), width(line)});
    return stops;
}

std::vector<TextFonts::Size::PlacedGlyph> TextFonts::Size::shape(std::string_view line) {
    std::vector<TTF_DrawOperation> operations;
    TTF_TextEngine engine;
    SDL_INIT_INTERFACE(&engine);
    engine.userdata = &operations;
    engine.CreateText = [](void* result, TTF_Text* text) {
        const TTF_TextData& data = *text->internal;
        static_cast<std::vector<TTF_DrawOperation>*>(result)->assign(data.ops, data.ops + data.num_ops);
        text->internal->engine_text = result;
        return true;
    };
    engine.DestroyText = [](void*, TTF_Text*) {};
    if (line.empty()) {
        return {};
    }
    const std::unique_ptr<TTF_Text, DestroyText> text(TTF_CreateText(&engine, main.get(), line.data(), line.size()));
    if (!text || !TTF_UpdateText(text.get())) {
        beagle::logger().writeRepeating("dalmatian.text", beagle::Severity::Error, "dalmatian",
                                        std::format("text could not be laid out: {}", SDL_GetError()));
        return {};
    }

    std::vector<PlacedGlyph> glyphs;
    int highest = 0;
    bool first = true;
    for (const TTF_DrawOperation& operation : operations) {
        if (operation.cmd == TTF_DRAW_COMMAND_COPY) {
            const TTF_CopyOperation& copy = operation.copy;
            glyphs.push_back({copy.glyph_font, copy.glyph_index, copy.dst.x - copy.src.x, copy.dst.y - copy.src.y});
            highest = first ? copy.dst.y : std::min(highest, copy.dst.y);
            first = false;
        }
    }
    // SDL_ttf moves the whole line down if something in it is higher than the font says. A character that is a glyph of
    // its own shows by how much.
    int moved = 0;
    if (highest == 0) {
        for (const TTF_DrawOperation& operation : operations) {
            const TTF_CopyOperation& copy = operation.copy;
            if (operation.cmd != TTF_DRAW_COMMAND_COPY || copy.src.y != 0) {
                continue;
            }
            std::string_view rest = line.substr(static_cast<std::size_t>(copy.text_offset));
            const Uint32 character = nextCharacter(rest);
            int left = 0;
            int right = 0;
            int bottom = 0;
            int top = 0;
            if (TTF_GetGlyphMetrics(copy.glyph_font, character, &left, &right, &bottom, &top, nullptr) &&
                right - left == copy.src.w && top - bottom == copy.src.h) {
                moved = std::max(copy.dst.y - (TTF_GetFontAscent(copy.glyph_font) - top), 0);
                break;
            }
        }
    }
    for (PlacedGlyph& glyph : glyphs) {
        // SDL_ttf lines up the tops of different fonts. Text needs their baselines in one place.
        glyph.y -= moved + TTF_GetFontAscent(glyph.font);
    }
    return glyphs;
}

Result<TextFonts::Size::Glyph> TextFonts::Size::draw(TTF_Font* font, std::uint32_t index) {
    TTF_ImageType type = TTF_IMAGE_INVALID;
    const std::unique_ptr<SDL_Surface, DestroySurface> surface(TTF_GetGlyphImageForIndex(font, index, &type));
    if (!surface) {
        return Error(ErrorCode::InvalidData, std::format("a character could not be drawn: {}", SDL_GetError()));
    }
    const Image image = withBorder(*surface, type == TTF_IMAGE_COLOR);
    std::optional<Skyline::Position> position;
    if (!pages_.empty()) {
        position = pages_.back().free.add(image.size);
    }
    if (!position) {
        constexpr int largestPage = 4096;
        const int largest = std::max(image.size.width, image.size.height);
        if (largest > largestPage) {
            return Error(ErrorCode::Unsupported, "a character is too large to be drawn");
        }
        const auto wanted = std::bit_ceil(static_cast<unsigned>(std::ceil(lineHeight * 8.0f)));
        const int side = std::max(std::clamp(static_cast<int>(wanted), 256, 2048),
                                  static_cast<int>(std::bit_ceil(static_cast<unsigned>(largest))));
        MUTT_TRY_ASSIGN(const TextureId texture, gpu.createTexture({.size = {side, side}}));
        pages_.push_back({texture, side, Skyline(side)});
        position = pages_.back().free.add(image.size);
    }
    const Page& page = pages_.back();
    MUTT_TRY(gpu.updateTexture(page.texture, position->x, position->y, image.size, image.pixels));
    const auto side = static_cast<float>(page.side);
    return Glyph{page.texture, image.size,
                 {static_cast<float>(position->x) / side, static_cast<float>(position->y) / side,
                  static_cast<float>(image.size.width) / side, static_cast<float>(image.size.height) / side}};
}

TextFonts::Size::Glyph TextFonts::Size::glyph(const PlacedGlyph& placed) {
    const std::pair key(placed.font, placed.index);
    const auto known = glyphs_.find(key);
    if (known != glyphs_.end()) {
        return known->second;
    }
    auto drawn = draw(placed.font, placed.index);
    if (!drawn) {
        beagle::logger().writeRepeating("dalmatian.glyph", beagle::Severity::Error, "dalmatian", drawn.error().text());
        return glyphs_[key] = {};
    }
    return glyphs_[key] = *drawn;
}

// --- TextFonts ---------------------------------------------------------------------------------------------------

TextFonts::TextFonts(GpuDevice& gpu, std::shared_ptr<FontLibrary> library)
    : gpu_(gpu), library_(std::move(library)), clock_(secondsNow) {}

TextFonts::~TextFonts() = default;

Result<std::unique_ptr<TextFonts>> TextFonts::create(GpuDevice& gpu, std::shared_ptr<FontLibrary> library) {
    const auto data = std::as_bytes(std::span(resources::engine_font));
    auto bytes = std::make_shared<const Font::Bytes>(data.begin(), data.end());
    MUTT_TRY_ASSIGN(const Font::Metrics metrics, library->measure(*bytes));
    std::unique_ptr<TextFonts> fonts(new TextFonts(gpu, std::move(library)));
    fonts->engineFont_ = std::make_unique<Font>(std::move(bytes), metrics, FontSettings());
    fonts->now_ = fonts->clock_();
    return fonts;
}

void TextFonts::setDefaults(labrador::AssetRef<Font> font, std::vector<labrador::AssetRef<Font>> fallbacks) {
    default_ = std::move(font);
    fallbacks_ = std::move(fallbacks);
}

const Font& TextFonts::fontFor(const labrador::AssetRef<Font>& font) const {
    return font ? *font : default_ ? *default_ : *engineFont_;
}

void TextFonts::closeUnused() {
    now_ = clock_();
    std::erase_if(sizes_, [&](const auto& entry) { return now_ - entry.second->lastUsed > secondsUntilClosed; });

    // The files of the default fonts can change too.
    std::vector<std::uint64_t>& used = currentDefaults_;
    used.clear();
    used.push_back(default_ ? default_->id() : 0);
    for (const auto& fallback : fallbacks_) {
        used.push_back(fallback ? fallback->id() : 0);
    }
    if (used != usedDefaults_) {
        usedDefaults_ = used;
        sizes_.clear();
        ++generation_;
    }
}

float TextFonts::glyphLineHeight(float pixels) {
    // A little less, so that rounding errors do not lead to the next size.
    const float wanted = pixels - 0.01f;
    const float step = wanted <= 32.0f ? 1.0f : wanted <= 64.0f ? 4.0f : wanted <= 128.0f ? 8.0f : wanted <= 256.0f ? 16.0f : 32.0f;
    return std::clamp(std::ceil(wanted / step) * step, 8.0f, largestLine);
}

std::shared_ptr<TextFonts::Size> TextFonts::open(const Font& font, float lineHeight) {
    const float ownSize = font.settings().pixelSize;
    const std::pair key(font.id(), ownSize > 0.0f ? 0 : static_cast<int>(lineHeight));
    if (const auto known = sizes_.find(key); known != sizes_.end()) {
        known->second->lastUsed = now_;
        return known->second;
    }

    const float fontSize = ownSize > 0.0f ? ownSize : lineHeight / font.metrics().lineHeight;
    auto size = std::make_shared<Size>(gpu_);
    size->library = library_;
    size->filter = font.settings().filter;
    size->lineHeight = fontSize * font.metrics().lineHeight;
    size->baseline = std::round(font.metrics().baseline * size->lineHeight);
    size->lastUsed = now_;

    auto main = library_->open(*font.bytes(), fontSize);
    if (!main) {
        beagle::logger().writeRepeating("dalmatian.font", beagle::Severity::Error, "dalmatian", main.error().text());
        return nullptr;
    }
    size->bytes.push_back(font.bytes());
    size->main = std::move(main).value();

    std::vector<const Font*> others;
    const auto want = [&](const Font* other) {
        if (other && other != &font && std::ranges::find(others, other) == others.end()) {
            others.push_back(other);
        }
    };
    for (const auto& fallback : font.settings().fallbacks) {
        want(fallback.get());
    }
    want(default_.get());
    for (const auto& fallback : fallbacks_) {
        want(fallback.get());
    }
    want(engineFont_.get());
    for (const Font* other : others) {
        auto opened = library_->open(*other->bytes(), fontSize);
        if (!opened || !TTF_AddFallbackFont(size->main.get(), opened->get())) {
            beagle::logger().writeRepeating("dalmatian.font", beagle::Severity::Error, "dalmatian",
                                            opened ? SDL_GetError() : opened.error().text());
            continue;
        }
        size->bytes.push_back(other->bytes());
        size->fallbacks.push_back(std::move(opened).value());
    }
    sizes_.emplace(key, size);
    return size;
}

void TextFonts::reportMissing(const Size& size, std::string_view text) {
    while (!text.empty()) {
        const std::string_view before = text;
        const Uint32 character = nextCharacter(text);
        if (character == 0 && text.size() == before.size()) {
            return;
        }
        if (!isInvisible(character) && !TTF_FontHasGlyph(size.main.get(), character) &&
            reported_.insert(character).second) {
            MUTT_LOG_WARN("dalmatian", "no font has the character \"{}\" (U+{:04X}), so a box is drawn",
                          before.substr(0, before.size() - text.size()), character);
        }
    }
}

}  // namespace mutt::dalmatian
