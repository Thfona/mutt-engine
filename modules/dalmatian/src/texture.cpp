#include "mutt/dalmatian/texture.h"

#include "mutt/beagle/log.h"
#include "mutt/collie/serialize.h"

namespace mutt::dalmatian {

Result<std::unique_ptr<Texture>> createTexture(GpuDevice& gpu, const Image& premultiplied, TextureSettings settings) {
    MUTT_TRY_ASSIGN(const TextureId id, gpu.createTexture({.size = premultiplied.size}));
    auto texture = std::make_unique<Texture>(gpu, id, premultiplied.size, settings);
    MUTT_TRY(gpu.updateTexture(id, 0, 0, premultiplied.size, premultiplied.pixels));
    return texture;
}

Result<Texture::Decoded> TextureLoader::decode(std::span<const std::byte> bytes, const collie::Value& settings) {
    Texture::Decoded decoded;
    MUTT_TRY_ASSIGN(decoded.settings, collie::readStruct<TextureSettings>(registry_, settings, "texture settings"));
    MUTT_TRY_ASSIGN(decoded.image, decodePng(bytes));
    premultiply(decoded.image);
    return decoded;
}

Result<std::unique_ptr<Texture>> TextureLoader::finalize(Texture::Decoded decoded, labrador::LoadContext&) {
    return createTexture(gpu_, decoded.image, decoded.settings);
}

std::shared_ptr<Texture> TextureLoader::placeholder() {
    if (!placeholder_) {
        constexpr int size = 32;
        constexpr int square = 8;
        Image image{{size, size}, {}};
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                const bool magenta = (x / square + y / square) % 2 == 0;
                const std::byte value{static_cast<unsigned char>(magenta ? 255 : 0)};
                image.pixels.insert(image.pixels.end(), {value, std::byte{0}, value, std::byte{255}});
            }
        }
        auto texture = createTexture(gpu_, image, {});
        if (!texture) {
            MUTT_LOG_ERROR("dalmatian", "{}", texture.error().text());
            return nullptr;
        }
        placeholder_ = std::move(texture).value();
    }
    return placeholder_;
}

}  // namespace mutt::dalmatian
