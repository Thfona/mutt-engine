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

Result<void> NullGpuDevice::copyTexture(TextureId from, int x, int y, PixelSize size, TextureId to) {
    const Texture* source = find(from);
    MUTT_ASSERT_MSG(source, "the texture does not exist");
    const PixelSize whole = source->desc.size;
    MUTT_ASSERT(x >= 0 && y >= 0 && x + size.width <= whole.width && y + size.height <= whole.height);
    const auto pixel = static_cast<std::size_t>(bytesPerPixel(source->desc.format));
    std::vector<std::byte> pixels;
    for (int line = y; line < y + size.height; ++line) {
        const auto start = source->pixels.begin() + static_cast<std::ptrdiff_t>(
            static_cast<std::size_t>(line * whole.width + x) * pixel);
        pixels.insert(pixels.end(), start,
                      start + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(size.width) * pixel));
    }
    return updateTexture(to, 0, 0, size, pixels);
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
    std::vector<ShaderUse> uses;
    for (const DrawCall& draw : pass.draws) {
        MUTT_ASSERT_MSG(draw.texture == TextureId::None || find(draw.texture), "a texture that is gone is drawn");
        if (draw.use) {
            MUTT_ASSERT_MSG(std::ranges::all_of(draw.use->textures,
                                                [&](const ShaderTexture& used) { return find(used.texture); }),
                            "a shader uses a texture that is gone");
            uses.push_back(*draw.use);
        }
    }
    passes_.push_back({pass.target, pass.clear, {pass.uniforms.begin(), pass.uniforms.end()},
                       {pass.vertices.begin(), pass.vertices.end()}, {pass.draws.begin(), pass.draws.end()},
                       std::move(uses), {pass.frame.begin(), pass.frame.end()}});
    return {};
}

Result<void> NullGpuDevice::endFrame() {
    MUTT_ASSERT(inFrame_);
    inFrame_ = false;
    return {};
}

Result<void> NullGpuDevice::setVerticalSync(bool on) {
    MUTT_ASSERT(!inFrame_);
    if (fixedVerticalSync_ && on != verticalSync_) {
        return Error(ErrorCode::Unavailable, "vertical sync cannot be turned off on this system");
    }
    verticalSync_ = on;
    return {};
}

}  // namespace mutt::dalmatian
