#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "mutt/basenji/result.h"
#include "mutt/newfoundland/platform.h"

namespace mutt::dalmatian {

// Pixels as red, green, blue, and alpha with 8 bits each, in rows from the top down.
struct Image {
    newfoundland::PixelSize size;
    std::vector<std::byte> pixels;
    friend bool operator==(const Image&, const Image&) = default;
};

// Straight alpha, as in the file.
Result<Image> decodePng(std::span<const std::byte> bytes);
Result<std::vector<std::byte>> encodePng(const Image& image);

// Multiplies the colours by alpha, which avoids dark edges around transparent sprites.
void premultiply(Image& image);

}  // namespace mutt::dalmatian
