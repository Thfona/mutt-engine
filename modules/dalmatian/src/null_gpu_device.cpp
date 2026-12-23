#include <algorithm>
#include <cstring>

#include "mutt/basenji/assert.h"
#include "mutt/dalmatian/gpu_device.h"

namespace mutt::dalmatian {

int bytesPerPixel(TextureFormat format) { return format == TextureFormat::Rgba16Float ? 8 : 4; }

NullGpuDevice::Texture* NullGpuDevice::find(TextureId texture) {
    const auto it = std::ranges::find(textures_, texture, &Texture::id);
    return it == textures_.end() ? nullptr : &*it;
}

Result<TextureId> NullGpuDevice::createTexture(const TextureDesc& desc) {
    if (desc.size.width <= 0 || desc.size.height <= 0) {
        return Error(ErrorCode::InvalidArgument, "a texture needs a size");
    }
    const auto id = static_cast<TextureId>(nextId_++);
    const std::size_t bytes = static_cast<std::size_t>(desc.size.width) * static_cast<std::size_t>(desc.size.height) *
                              static_cast<std::size_t>(bytesPerPixel(desc.format));
    textures_.push_back({id, desc, std::vector<std::byte>(bytes)});
    return id;
}

Result<void> NullGpuDevice::updateTexture(TextureId texture, int x, int y, PixelSize size,
                                          std::span<const std::byte> pixels) {
    Texture* target = find(texture);
    MUTT_ASSERT_MSG(target, "the texture does not exist");
    const PixelSize whole = target->desc.size;
    MUTT_ASSERT(x >= 0 && y >= 0 && x + size.width <= whole.width && y + size.height <= whole.height);
    const auto pixel = static_cast<std::size_t>(bytesPerPixel(target->desc.format));
    const std::size_t row = static_cast<std::size_t>(size.width) * pixel;
    MUTT_ASSERT(pixels.size() == row * static_cast<std::size_t>(size.height));
    for (std::size_t line = 0; line < static_cast<std::size_t>(size.height); ++line) {
        const std::size_t start = ((static_cast<std::size_t>(y) + line) * static_cast<std::size_t>(whole.width) +
                                   static_cast<std::size_t>(x)) * pixel;
        std::memcpy(target->pixels.data() + start, pixels.data() + line * row, row);
    }
    return {};
}

void NullGpuDevice::destroyTexture(TextureId texture) {
    std::erase_if(textures_, [&](const Texture& entry) { return entry.id == texture; });
}

Result<std::vector<std::byte>> NullGpuDevice::readTexture(TextureId texture) {
    const Texture* source = find(texture);
    MUTT_ASSERT_MSG(source, "the texture does not exist");
    return source->pixels;
}

Result<ProgramId> NullGpuDevice::createProgram(const ProgramDesc&) {
    ++programs_;
    return static_cast<ProgramId>(nextId_++);
}

void NullGpuDevice::destroyProgram(ProgramId program) {
    if (program != ProgramId::None) {
        --programs_;
    }
}

Result<std::optional<RenderTarget>> NullGpuDevice::beginFrame() {
    MUTT_ASSERT(!inFrame_);
    inFrame_ = true;
    passes_.clear();
    return std::optional(RenderTarget{TextureId::None, size_, TextureFormat::Rgba8});
}

Result<void> NullGpuDevice::submit(const Pass& pass) {
    MUTT_ASSERT(inFrame_);
    for (const DrawCall& draw : pass.draws) {
        MUTT_ASSERT_MSG(draw.texture == TextureId::None || find(draw.texture), "a texture that is gone is drawn");
    }
    passes_.push_back({pass.target, pass.clear, {pass.uniforms.begin(), pass.uniforms.end()},
                       {pass.vertices.begin(), pass.vertices.end()}, {pass.draws.begin(), pass.draws.end()}});
    return {};
}

Result<void> NullGpuDevice::endFrame() {
    MUTT_ASSERT(inFrame_);
    inFrame_ = false;
    return {};
}

}  // namespace mutt::dalmatian
