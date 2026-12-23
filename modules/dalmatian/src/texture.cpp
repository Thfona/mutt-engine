#include "mutt/dalmatian/texture.h"

#include "mutt/beagle/log.h"
#include "mutt/collie/serialize.h"

namespace mutt::dalmatian {

Texture::~Texture() {
    if (!packed_) {
        gpu_->destroyTexture(own_.texture);
    }
}

Rect Texture::textureArea(const Rect& region) const {
    const TexturePlace& at = place();
    const auto width = static_cast<float>(at.textureSize.width);
    const auto height = static_cast<float>(at.textureSize.height);
    return {(static_cast<float>(at.x) + region.x) / width, (static_cast<float>(at.y) + region.y) / height,
            region.width / width, region.height / height};
}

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

Result<std::unique_ptr<Texture>> TextureLoader::finalize(Texture::Decoded decoded, labrador::LoadContext& context) {
    const TextureSettings& settings = decoded.settings;
    if (!settings.pack || settings.wrap != Wrap::Clamp || !TexturePacker::fits(decoded.image.size)) {
        return createTexture(gpu_, decoded.image, settings);
    }
    // A new version of the same size takes the place of the old one.
    const Texture* before = context.previous<Texture>();
    if (before && before->packed_ && before->packed_->size() == decoded.image.size &&
        before->packed_->filter() == settings.filter) {
        MUTT_TRY(before->packed_->replace(decoded.image));
        return std::make_unique<Texture>(before->packed_, settings);
    }
    MUTT_TRY_ASSIGN(auto packed, packer_->add(decoded.image, settings.filter));
    return std::make_unique<Texture>(std::move(packed), settings);
}

void TextureLoader::collected() {
    if (const auto combined = packer_->combinePages(); !combined) {
        MUTT_LOG_WARN("dalmatian", "shared textures could not be combined: {}", combined.error().text());
    }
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
        // Repeats, so that every part of it can be seen, whatever region a sprite shows.
        auto texture = createTexture(gpu_, image, {.wrap = Wrap::Repeat, .pack = false});
        if (!texture) {
            MUTT_LOG_ERROR("dalmatian", "{}", texture.error().text());
            return nullptr;
        }
        placeholder_ = std::move(texture).value();
    }
    return placeholder_;
}

}  // namespace mutt::dalmatian
