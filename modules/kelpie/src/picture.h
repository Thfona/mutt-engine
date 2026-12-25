#pragma once

#include <cstddef>
#include <vector>

#include "mutt/dalmatian/gpu_device.h"
#include "mutt/dalmatian/image.h"

namespace mutt::kelpie {

// What was drawn to a texture, as a PNG file.
inline Result<std::vector<std::byte>> readPicture(dalmatian::GpuDevice& gpu, dalmatian::TextureId texture,
                                                  newfoundland::PixelSize size) {
    MUTT_TRY_ASSIGN(std::vector<std::byte> pixels, gpu.readTexture(texture));
    dalmatian::Image image{size, std::move(pixels)};
    // A window has no transparent parts either.
    for (std::size_t i = 3; i < image.pixels.size(); i += 4) {
        image.pixels[i] = std::byte{255};
    }
    return dalmatian::encodePng(image);
}

}  // namespace mutt::kelpie
