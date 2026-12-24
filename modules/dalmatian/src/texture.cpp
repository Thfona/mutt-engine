#include "mutt/dalmatian/texture.h"

#include <algorithm>
#include <span>

#include "mutt/beagle/log.h"
#include "mutt/collie/serialize.h"

namespace mutt::dalmatian {

Texture::~Texture() {
    if (!packed_) {
        gpu_->destroyTexture(own_.texture);
    }
    if (whole_ != TextureId::None) {
        gpu_->destroyTexture(whole_);
    }
}

Result<TextureId> Texture::whole() const {
    if (!packed_) {
        return own_.texture;
    }
    if (whole_ == TextureId::None) {
        MUTT_TRY_ASSIGN(const TextureId texture, gpu_->createTexture({.size = size_}));
        const TexturePlace& at = place();
        if (auto copied = gpu_->copyTexture(at.texture, at.x, at.y, size_, texture); !copied) {
            gpu_->destroyTexture(texture);
            return std::move(copied).error();
        }
        whole_ = texture;
    }
    return whole_;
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

bool TextureLoader::shares(const Texture::Decoded& decoded) {
    return decoded.settings.pack && decoded.settings.wrap == Wrap::Clamp && TexturePacker::fits(decoded.image.size);
}

Result<void> TextureLoader::uploadRows(Texture::Decoded& decoded, int rows) {
    const auto [width, height] = decoded.image.size;
    const auto rowBytes = decoded.image.pixels.size() / static_cast<std::size_t>(height);
    Texture::Upload& upload = *decoded.upload;
    const auto pixels = std::span(decoded.image.pixels)
                            .subspan(static_cast<std::size_t>(upload.rows) * rowBytes,
                                     static_cast<std::size_t>(rows) * rowBytes);
    MUTT_TRY(gpu_.updateTexture(upload.texture->own_.texture, 0, upload.rows, {width, rows}, pixels));
    upload.rows += rows;
    return {};
}

Result<bool> TextureLoader::prepare(Texture::Decoded& decoded, labrador::UploadBudget& budget) {
    const std::size_t bytes = decoded.image.pixels.size();
    const auto [width, height] = decoded.image.size;
    if (!decoded.upload && (bytes <= budget.left || (shares(decoded) && budget.left == budget.total))) {
        budget.left -= std::min(bytes, budget.left);
        return true;  // finalize sends it in one piece
    }
    if (!decoded.upload && (bytes <= budget.total || shares(decoded))) {
        return false;  // whole in a later frame
    }
    if (!decoded.upload) {
        MUTT_TRY_ASSIGN(const TextureId id, gpu_.createTexture({.size = decoded.image.size}));
        decoded.upload = std::make_shared<Texture::Upload>();
        decoded.upload->texture = std::make_unique<Texture>(gpu_, id, decoded.image.size, decoded.settings);
    }
    const std::size_t rowBytes = bytes / static_cast<std::size_t>(height);
    auto rows = static_cast<int>(std::min(budget.left / rowBytes, static_cast<std::size_t>(height)));
    if (rows == 0 && budget.left == budget.total) {
        rows = 1;
    }
    rows = std::min(rows, height - decoded.upload->rows);
    if (rows > 0) {
        MUTT_TRY(uploadRows(decoded, rows));
        budget.left -= std::min(static_cast<std::size_t>(rows) * rowBytes, budget.left);
    }
    return decoded.upload->rows == height;
}

Result<std::unique_ptr<Texture>> TextureLoader::finalize(Texture::Decoded decoded, labrador::LoadContext& context) {
    const TextureSettings& settings = decoded.settings;
    if (decoded.upload) {
        if (const int left = decoded.image.size.height - decoded.upload->rows; left > 0) {
            MUTT_TRY(uploadRows(decoded, left));
        }
        return std::move(decoded.upload->texture);
    }
    if (!shares(decoded)) {
        return createTexture(gpu_, decoded.image, settings);
    }
    // A new version of the same size takes the place of the old one.
    const Texture* before = context.previous<Texture>();
    if (before && before->packed_ && before->packed_->size() == decoded.image.size &&
        before->packed_->filter() == settings.filter) {
        MUTT_TRY(before->packed_->replace(decoded.image));
        return std::make_unique<Texture>(gpu_, before->packed_, settings);
    }
    MUTT_TRY_ASSIGN(auto packed, packer_->add(decoded.image, settings.filter));
    return std::make_unique<Texture>(gpu_, std::move(packed), settings);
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
