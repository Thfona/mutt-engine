#include "mutt/dalmatian/image.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>

namespace mutt::dalmatian {
namespace {

struct SurfaceDeleter {
    void operator()(SDL_Surface* surface) const { SDL_DestroySurface(surface); }
};
using Surface = std::unique_ptr<SDL_Surface, SurfaceDeleter>;

// The largest texture that every supported GPU accepts.
constexpr std::uint32_t maximumSize = 16384;

// The size in the header, so that a small file cannot make the decoder fill the memory. A PNG file has it at a fixed
// place, after its signature and the length and name of the first chunk.
bool isTooLarge(std::span<const std::byte> bytes) {
    constexpr std::size_t first = 16;
    if (bytes.size() < first + 8) {
        return false;
    }
    const auto number = [&](std::size_t at) {
        std::uint32_t result = 0;
        for (std::size_t i = 0; i < 4; ++i) {
            result = result << 8 | std::to_integer<std::uint32_t>(bytes[at + i]);
        }
        return result;
    };
    return number(0) == 0x89504E47 && std::max(number(first), number(first + 4)) > maximumSize;
}

}  // namespace

Result<Image> decodePng(std::span<const std::byte> bytes) {
    if (bytes.empty()) {
        return Error(ErrorCode::InvalidData, "not a valid PNG file: it is empty");
    }
    if (isTooLarge(bytes)) {
        return Error(ErrorCode::InvalidData, "images can be at most 16384 pixels wide and high");
    }
    SDL_IOStream* stream = SDL_IOFromConstMem(bytes.data(), bytes.size());
    const Surface file(stream ? SDL_LoadPNG_IO(stream, true) : nullptr);
    if (!file) {
        return Error(ErrorCode::InvalidData, std::string("not a valid PNG file: ") + SDL_GetError());
    }
    const Surface surface(SDL_ConvertSurface(file.get(), SDL_PIXELFORMAT_RGBA32));
    if (!surface) {
        return Error(ErrorCode::InvalidData, std::string("the image could not be converted: ") + SDL_GetError());
    }
    Image image{{surface->w, surface->h}, {}};
    const auto row = static_cast<std::size_t>(surface->w) * 4;
    image.pixels.resize(row * static_cast<std::size_t>(surface->h));
    for (std::size_t y = 0; y < static_cast<std::size_t>(surface->h); ++y) {
        std::memcpy(image.pixels.data() + y * row,
                    static_cast<const std::byte*>(surface->pixels) + y * static_cast<std::size_t>(surface->pitch), row);
    }
    return image;
}

Result<std::vector<std::byte>> encodePng(const Image& image) {
    const auto failed = [](const char* step) {
        return Error(ErrorCode::InvalidArgument, std::string(step) + ": " + SDL_GetError());
    };
    // SDL only reads from the pixels.
    const Surface surface(SDL_CreateSurfaceFrom(image.size.width, image.size.height, SDL_PIXELFORMAT_RGBA32,
                                                const_cast<std::byte*>(image.pixels.data()), image.size.width * 4));
    SDL_IOStream* stream = surface ? SDL_IOFromDynamicMem() : nullptr;
    if (!stream) {
        return failed("could not create an image");
    }
    if (!SDL_SavePNG_IO(surface.get(), stream, false)) {
        SDL_CloseIO(stream);
        return failed("could not write a PNG file");
    }
    std::vector<std::byte> bytes(static_cast<std::size_t>(SDL_TellIO(stream)));
    SDL_SeekIO(stream, 0, SDL_IO_SEEK_SET);
    const bool complete = SDL_ReadIO(stream, bytes.data(), bytes.size()) == bytes.size();
    SDL_CloseIO(stream);
    if (!complete) {
        return failed("could not write a PNG file");
    }
    return bytes;
}

void premultiply(Image& image) {
    for (std::size_t i = 0; i + 3 < image.pixels.size(); i += 4) {
        const auto alpha = std::to_integer<std::uint32_t>(image.pixels[i + 3]);
        for (std::size_t channel = 0; channel < 3; ++channel) {
            const auto value = std::to_integer<std::uint32_t>(image.pixels[i + channel]);
            image.pixels[i + channel] = static_cast<std::byte>((value * alpha + 127) / 255);
        }
    }
}

}  // namespace mutt::dalmatian
