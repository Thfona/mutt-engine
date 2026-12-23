#include "font_library.h"

#include <format>

namespace mutt::dalmatian {
namespace {

Error failure(std::string_view what) {
    return Error(ErrorCode::InvalidData, std::format("{}: {}", what, SDL_GetError()));
}

}  // namespace

Result<OpenFont> FontLibrary::open(const Font::Bytes& bytes, float size) const {
    if (!ready_) {
        return Error(ErrorCode::Unavailable, "fonts cannot be used on this system");
    }
    SDL_IOStream* stream = SDL_IOFromConstMem(bytes.data(), bytes.size());
    if (!stream) {
        return failure("the font could not be read");
    }
    OpenFont font(TTF_OpenFontIO(stream, true, size));
    if (!font) {
        return failure("the font could not be read");
    }
    // Keeps the widths of text in proportion at every size.
    TTF_SetFontHinting(font.get(), TTF_HINTING_NONE);
    return font;
}

Result<Font::Metrics> FontLibrary::measure(const Font::Bytes& bytes) const {
    // Large, because the results are whole pixels.
    constexpr float size = 1000.0f;
    MUTT_TRY_ASSIGN(const OpenFont font, open(bytes, size));
    if (!TTF_FontIsScalable(font.get())) {
        return Error(ErrorCode::Unsupported, "the font has only fixed sizes");
    }
    const auto line = static_cast<float>(TTF_GetFontLineSkip(font.get()));
    const auto ascent = static_cast<float>(TTF_GetFontAscent(font.get()));
    const auto descent = static_cast<float>(TTF_GetFontDescent(font.get()));
    if (!(line >= 1.0f)) {
        return Error(ErrorCode::InvalidData, "the font has no line height");
    }
    // Extra room between lines is shared between top and bottom.
    return Font::Metrics{line / size, ((line - (ascent - descent)) * 0.5f + ascent) / line};
}

Uint32 nextCharacter(std::string_view& text) {
    const char* at = text.data();
    std::size_t left = text.size();
    const Uint32 character = left > 0 ? SDL_StepUTF8(&at, &left) : 0;
    text = {at, left};
    return character;
}

}  // namespace mutt::dalmatian
