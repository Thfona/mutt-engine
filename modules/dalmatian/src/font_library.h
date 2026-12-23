#pragma once

#include <SDL3_ttf/SDL_ttf.h>

#include <memory>

#include "mutt/dalmatian/font.h"

namespace mutt::dalmatian {

struct CloseFont {
    void operator()(TTF_Font* font) const { TTF_CloseFont(font); }
};
using OpenFont = std::unique_ptr<TTF_Font, CloseFont>;

// Keeps SDL_ttf ready. It must outlive every open font. Main thread only.
class FontLibrary {
public:
    FontLibrary() : ready_(TTF_Init()) {}
    ~FontLibrary() {
        if (ready_) {
            TTF_Quit();
        }
    }
    FontLibrary(const FontLibrary&) = delete;
    FontLibrary& operator=(const FontLibrary&) = delete;

    // The bytes must live as long as the open font.
    Result<OpenFont> open(const Font::Bytes& bytes, float size) const;
    // Also checks that the font can be used.
    Result<Font::Metrics> measure(const Font::Bytes& bytes) const;

private:
    bool ready_;
};

// Reads the character at the start of the text, and removes it. 0 at the end.
Uint32 nextCharacter(std::string_view& text);

}  // namespace mutt::dalmatian
