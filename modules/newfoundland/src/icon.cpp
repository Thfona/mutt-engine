#include "mutt/newfoundland/icon.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>

namespace mutt::newfoundland {
namespace {

using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;

Error iconError(const std::string& what) { return Error(ErrorCode::InvalidData, what + ": " + SDL_GetError()); }

Result<Surface> readIcon(std::span<const std::byte> png) {
    if (png.empty()) {
        return Error(ErrorCode::InvalidData, "not a valid PNG file: it is empty");
    }
    SDL_IOStream* stream = SDL_IOFromConstMem(png.data(), png.size());
    const Surface file(stream ? SDL_LoadPNG_IO(stream, true) : nullptr, &SDL_DestroySurface);
    if (!file) {
        return iconError("not a valid PNG file");
    }
    if (file->w != file->h) {
        return Error(ErrorCode::InvalidData, "an icon must be as wide as it is high");
    }
    Surface pixels(SDL_ConvertSurface(file.get(), SDL_PIXELFORMAT_RGBA32), &SDL_DestroySurface);
    if (!pixels) {
        return iconError("the image could not be converted");
    }
    return pixels;
}

}  // namespace

Result<int> iconSize(std::span<const std::byte> png) {
    MUTT_TRY_ASSIGN(const Surface icon, readIcon(png));
    return icon->w;
}

Result<std::vector<std::byte>> scaleIcon(std::span<const std::byte> png, int size) {
    MUTT_TRY_ASSIGN(const Surface icon, readIcon(png));
    const Surface scaled(SDL_CreateSurface(size, size, SDL_PIXELFORMAT_RGBA32), &SDL_DestroySurface);
    if (!scaled) {
        return iconError("could not create an image");
    }
    const double step = static_cast<double>(icon->w) / size;
    const auto* source = static_cast<const std::uint8_t*>(icon->pixels);
    auto* target = static_cast<std::uint8_t*>(scaled->pixels);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const double left = x * step;
            const double top = y * step;
            double sums[3] = {};
            double alpha = 0.0;
            double area = 0.0;
            for (int v = static_cast<int>(top); v < std::min<double>(icon->h, std::ceil(top + step)); ++v) {
                const double height = std::min<double>(v + 1, top + step) - std::max<double>(v, top);
                for (int u = static_cast<int>(left); u < std::min<double>(icon->w, std::ceil(left + step)); ++u) {
                    const double covered = height * (std::min<double>(u + 1, left + step) - std::max<double>(u, left));
                    const std::uint8_t* pixel = source + v * icon->pitch + u * 4;
                    // Colors count by how visible they are.
                    const double weight = covered * pixel[3];
                    for (int channel = 0; channel < 3; ++channel) {
                        sums[channel] += weight * pixel[channel];
                    }
                    alpha += weight;
                    area += covered;
                }
            }
            std::uint8_t* pixel = target + y * scaled->pitch + x * 4;
            for (int channel = 0; channel < 3; ++channel) {
                pixel[channel] = static_cast<std::uint8_t>(alpha > 0.0 ? std::lround(sums[channel] / alpha) : 0);
            }
            pixel[3] = static_cast<std::uint8_t>(area > 0.0 ? std::lround(alpha / area) : 0);
        }
    }
    SDL_IOStream* stream = SDL_IOFromDynamicMem();
    if (!stream || !SDL_SavePNG_IO(scaled.get(), stream, false)) {
        Error error = iconError("could not write a PNG file");
        if (stream) {
            SDL_CloseIO(stream);
        }
        return error;
    }
    std::vector<std::byte> bytes(static_cast<std::size_t>(SDL_TellIO(stream)));
    SDL_SeekIO(stream, 0, SDL_IO_SEEK_SET);
    const bool complete = SDL_ReadIO(stream, bytes.data(), bytes.size()) == bytes.size();
    SDL_CloseIO(stream);
    if (!complete) {
        return iconError("could not write a PNG file");
    }
    return bytes;
}

}  // namespace mutt::newfoundland
