#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "mutt/basenji/math.h"
#include "mutt/basenji/result.h"
#include "mutt/newfoundland/platform.h"

// The engine's own interface to the GPU. See docs/specs/dalmatian.md §1.

namespace mutt::dalmatian {

using newfoundland::PixelSize;

enum class TextureId : std::uint32_t { None = 0 };
// A pair of shaders with a vertex layout.
enum class ProgramId : std::uint32_t { None = 0 };

enum class TextureFormat : std::uint8_t { Rgba8, Bgra8, Rgba16Float };
enum class Filter : std::uint8_t { Nearest, Linear };
enum class Wrap : std::uint8_t { Clamp, Repeat };
// Colours are premultiplied.
enum class Blend : std::uint8_t { None, Alpha, Add };
enum class Topology : std::uint8_t { TriangleStrip, Lines };

struct TextureDesc {
    PixelSize size;
    TextureFormat format = TextureFormat::Rgba8;
    // Can be drawn to and read back.
    bool target = false;
};

// Shaders are created from data, so that those of a game take the same path as those of the engine.
struct ShaderCode {
    std::span<const std::byte> dxil;
    std::span<const std::byte> spirv;
    std::uint32_t samplers = 0;
    std::uint32_t storageTextures = 0;
    std::uint32_t storageBuffers = 0;
    std::uint32_t uniformBuffers = 0;
};

enum class VertexFormat : std::uint8_t { Float2, Float4, Color8 };
struct VertexAttribute {
    VertexFormat format;
    std::uint32_t offset;
};

struct ProgramDesc {
    ShaderCode vertex;
    ShaderCode fragment;
    std::vector<VertexAttribute> attributes;
    std::uint32_t stride = 0;
    // Whether an element of the vertex data is an instance instead of a vertex.
    bool perInstance = false;
    Topology topology = Topology::TriangleStrip;
};

// Drawing always goes to a given target. No code may assume that it is the window.
struct RenderTarget {
    TextureId texture = TextureId::None;  // None is the window
    PixelSize size;
    TextureFormat format = TextureFormat::Rgba8;
    // Where the area to draw to begins, in pixels from the top left. Nothing is drawn outside it, but a pass that clears
    // the target clears all of it.
    int left = 0;
    int top = 0;
    friend bool operator==(const RenderTarget&, const RenderTarget&) = default;
};

// What the shader of a game reads besides the image that is drawn.
struct ShaderTexture {
    TextureId texture = TextureId::None;
    Filter filter = Filter::Nearest;
    Wrap wrap = Wrap::Clamp;
    friend bool operator==(const ShaderTexture&, const ShaderTexture&) = default;
};
struct ShaderUse {
    std::vector<std::byte> values{};
    std::vector<ShaderTexture> textures{};
    friend bool operator==(const ShaderUse&, const ShaderUse&) = default;
};

struct DrawCall {
    ProgramId program = ProgramId::None;
    Blend blend = Blend::Alpha;
    // None for a program without a sampler.
    TextureId texture = TextureId::None;
    Filter filter = Filter::Nearest;
    Wrap wrap = Wrap::Clamp;
    // Elements of the pass's vertex data.
    std::uint32_t first = 0;
    std::uint32_t count = 0;
    // For a program that reads how much light there is. It comes after the image.
    TextureId light = TextureId::None;
    // For the shader of a game. Must exist until the pass has been submitted. Its textures come after the others.
    const ShaderUse* use = nullptr;
};

// Everything that is drawn to one target in one go.
struct Pass {
    RenderTarget target;
    // Keeps what is there if it is empty.
    std::optional<Color> clear;
    std::span<const std::byte> uniforms;
    std::span<const std::byte> vertices;
    std::span<const DrawCall> draws;
    // For the pixels: what is the same for the whole pass.
    std::span<const std::byte> frame{};
};

class GpuDevice {
public:
    virtual ~GpuDevice() = default;

    virtual Result<TextureId> createTexture(const TextureDesc& desc) = 0;
    // Replaces an area with rows of pixels from the top down, in the format of the texture.
    virtual Result<void> updateTexture(TextureId texture, int x, int y, PixelSize size,
                                       std::span<const std::byte> pixels) = 0;
    // Copies an area to the top left of another texture with the same format. Not during a frame that draws to the source.
    virtual Result<void> copyTexture(TextureId from, int x, int y, PixelSize size, TextureId to) = 0;
    virtual void destroyTexture(TextureId texture) = 0;
    // Waits until the texture is drawn. For tests and tools.
    virtual Result<std::vector<std::byte>> readTexture(TextureId texture) = 0;

    virtual Result<ProgramId> createProgram(const ProgramDesc& desc) = 0;
    virtual void destroyProgram(ProgramId program) = 0;

    // Between these calls, passes are collected. Returns the window, or nothing if there is none to draw to right now,
    // for example because it is minimized.
    virtual Result<std::optional<RenderTarget>> beginFrame() = 0;
    virtual Result<void> submit(const Pass& pass) = 0;
    virtual Result<void> endFrame() = 0;

    // Whether frames wait for the display. Fails if the system cannot do it, and then nothing changes. Not during a frame.
    virtual Result<void> setVerticalSync(bool on) = 0;
    virtual bool verticalSync() const = 0;

    // In pixels.
    virtual PixelSize windowSize() const = 0;
    // The adapter and backend, for the log.
    virtual std::string description() const = 0;
};

// Accepts every call and remembers the passes of the last frame.
class NullGpuDevice final : public GpuDevice {
public:
    struct RecordedPass {
        RenderTarget target;
        std::optional<Color> clear;
        std::vector<std::byte> uniforms;
        std::vector<std::byte> vertices;
        std::vector<DrawCall> draws;
        std::vector<ShaderUse> uses;  // of the draw calls with one, in the same order
        std::vector<std::byte> frame;
    };

    Result<TextureId> createTexture(const TextureDesc& desc) override;
    Result<void> updateTexture(TextureId texture, int x, int y, PixelSize size,
                               std::span<const std::byte> pixels) override;
    Result<void> copyTexture(TextureId from, int x, int y, PixelSize size, TextureId to) override;
    void destroyTexture(TextureId texture) override;
    // Returns the pixels from updateTexture, because nothing is drawn.
    Result<std::vector<std::byte>> readTexture(TextureId texture) override;
    Result<ProgramId> createProgram(const ProgramDesc& desc) override;
    void destroyProgram(ProgramId program) override;
    Result<std::optional<RenderTarget>> beginFrame() override;
    Result<void> submit(const Pass& pass) override;
    Result<void> endFrame() override;
    Result<void> setVerticalSync(bool on) override;
    bool verticalSync() const override { return verticalSync_; }
    PixelSize windowSize() const override { return size_; }
    std::string description() const override { return "none"; }

    void setWindowSize(PixelSize size) { size_ = size; }
    // As on a system that always waits for the display.
    void refuseVerticalSyncChanges() { fixedVerticalSync_ = true; }
    // Since the last beginFrame.
    const std::vector<RecordedPass>& passes() const { return passes_; }
    std::size_t textureCount() const { return textures_.size(); }
    std::size_t programCount() const { return programs_; }

private:
    struct Texture {
        TextureId id;
        TextureDesc desc;
        std::vector<std::byte> pixels;
    };
    Texture* find(TextureId texture);

    PixelSize size_{1280, 720};
    std::vector<Texture> textures_;
    std::vector<RecordedPass> passes_;
    std::uint32_t nextId_ = 1;
    std::size_t programs_ = 0;
    bool inFrame_ = false;
    bool verticalSync_ = true;
    bool fixedVerticalSync_ = false;
};

struct GpuOptions {
    // "d3d12" or "vulkan". Empty lets SDL choose.
    std::string backend{};
    bool verticalSync = true;
    // Checks every call. Slow, and needs the graphics tools of the system.
    bool validate = false;
};

// Draws to a window of the SDL platform.
Result<std::unique_ptr<GpuDevice>> createGpuDevice(newfoundland::Platform& platform, newfoundland::WindowId window,
                                                   const GpuOptions& options = {});
// Draws to textures only, and works without a display.
Result<std::unique_ptr<GpuDevice>> createOffscreenGpuDevice(const GpuOptions& options = {});

int bytesPerPixel(TextureFormat format);

}  // namespace mutt::dalmatian
