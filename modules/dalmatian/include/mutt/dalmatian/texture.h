#pragma once

#include <memory>

#include "mutt/basenji/math.h"
#include "mutt/dalmatian/gpu_device.h"
#include "mutt/dalmatian/image.h"
#include "mutt/labrador/asset_manager.h"

namespace mutt::dalmatian {

// The settings in the .meta file of an image.
struct TextureSettings {
    Filter filter = Filter::Nearest;
    Wrap wrap = Wrap::Clamp;
};

// An image on the GPU, with premultiplied alpha.
class Texture {
public:
    static constexpr const char* assetTypeName = "Texture";
    struct Decoded {
        Image image;
        TextureSettings settings;
    };

    Texture(GpuDevice& gpu, TextureId id, PixelSize size, TextureSettings settings)
        : gpu_(&gpu), id_(id), size_(size), settings_(settings) {}
    ~Texture() { gpu_->destroyTexture(id_); }
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    TextureId id() const { return id_; }
    PixelSize size() const { return size_; }
    Filter filter() const { return settings_.filter; }
    Wrap wrap() const { return settings_.wrap; }

private:
    GpuDevice* gpu_;
    TextureId id_;
    PixelSize size_;
    TextureSettings settings_;
};

Result<std::unique_ptr<Texture>> createTexture(GpuDevice& gpu, const Image& premultiplied, TextureSettings settings);

// Reads PNG files.
class TextureLoader final : public labrador::AssetLoader<Texture> {
public:
    TextureLoader(GpuDevice& gpu, const collie::TypeRegistry& registry) : gpu_(gpu), registry_(registry) {}
    Result<Texture::Decoded> decode(std::span<const std::byte> bytes, const collie::Value& settings) override;
    Result<std::unique_ptr<Texture>> finalize(Texture::Decoded decoded, labrador::LoadContext& context) override;
    // A magenta checkerboard.
    std::shared_ptr<Texture> placeholder() override;

private:
    GpuDevice& gpu_;
    const collie::TypeRegistry& registry_;
    std::shared_ptr<Texture> placeholder_;
};

}  // namespace mutt::dalmatian
