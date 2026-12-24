#pragma once

#include <memory>

#include "mutt/basenji/math.h"
#include "mutt/dalmatian/gpu_device.h"
#include "mutt/dalmatian/image.h"
#include "mutt/dalmatian/texture_packer.h"
#include "mutt/labrador/asset_manager.h"

namespace mutt::dalmatian {

// The settings in the .meta file of an image.
struct TextureSettings {
    Filter filter = Filter::Nearest;
    Wrap wrap = Wrap::Clamp;
    // Whether a small image can share a texture with others.
    bool pack = true;
    friend bool operator==(const TextureSettings&, const TextureSettings&) = default;
};

// An image on the GPU, with premultiplied alpha.
class Texture {
public:
    static constexpr const char* assetTypeName = "Texture";
    // A large image that is on its way to the GPU.
    struct Upload {
        std::unique_ptr<Texture> texture;
        int rows = 0;  // that have arrived
    };
    struct Decoded {
        Image image;
        TextureSettings settings;
        std::shared_ptr<Upload> upload{};
    };

    // With a texture on the GPU of its own.
    Texture(GpuDevice& gpu, TextureId id, PixelSize size, TextureSettings settings)
        : gpu_(&gpu), own_{id, size}, size_(size), settings_(settings) {}
    // In a texture that it shares.
    Texture(GpuDevice& gpu, std::shared_ptr<PackedImage> packed, TextureSettings settings)
        : gpu_(&gpu), packed_(std::move(packed)), size_(packed_->size()), settings_(settings) {}
    ~Texture();
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    // Where the pixels are. This can change between frames, so it must not be kept.
    const TexturePlace& place() const { return packed_ ? packed_->place() : own_; }
    // The size of the image, which is not that of a shared texture.
    PixelSize size() const { return size_; }
    // An area of the image in the texture on the GPU, from 0 to 1.
    Rect textureArea(const Rect& region) const;
    // A texture that has only this image, for shaders that read it from 0 to 1. It is made of a shared one when it is
    // needed first.
    Result<TextureId> whole() const;
    // The area it uses, also in a shared texture.
    labrador::AssetMemory memoryUse() const {
        return {.gpu = static_cast<std::size_t>(size_.width) * static_cast<std::size_t>(size_.height) * 4};
    }
    Filter filter() const { return settings_.filter; }
    Wrap wrap() const { return settings_.wrap; }

private:
    friend class TextureLoader;

    GpuDevice* gpu_ = nullptr;
    TexturePlace own_{};
    std::shared_ptr<PackedImage> packed_;
    PixelSize size_;
    TextureSettings settings_;
    mutable TextureId whole_ = TextureId::None;
};

Result<std::unique_ptr<Texture>> createTexture(GpuDevice& gpu, const Image& premultiplied, TextureSettings settings);

// Reads PNG files.
class TextureLoader final : public labrador::AssetLoader<Texture> {
public:
    TextureLoader(GpuDevice& gpu, const collie::TypeRegistry& registry)
        : gpu_(gpu), registry_(registry), packer_(TexturePacker::create(gpu)) {}
    Result<Texture::Decoded> decode(std::span<const std::byte> bytes, const collie::Value& settings) override;
    // Sends large images in strips. See docs/specs/dalmatian.md §7.6.
    Result<bool> prepare(Texture::Decoded& decoded, labrador::UploadBudget& budget) override;
    Result<std::unique_ptr<Texture>> finalize(Texture::Decoded decoded, labrador::LoadContext& context) override;
    // A magenta checkerboard.
    std::shared_ptr<Texture> placeholder() override;
    void collected() override;
    const std::shared_ptr<TexturePacker>& packer() const { return packer_; }

private:
    static bool shares(const Texture::Decoded& decoded);
    Result<void> uploadRows(Texture::Decoded& decoded, int rows);

    GpuDevice& gpu_;
    const collie::TypeRegistry& registry_;
    std::shared_ptr<TexturePacker> packer_;
    std::shared_ptr<Texture> placeholder_;
};

}  // namespace mutt::dalmatian
