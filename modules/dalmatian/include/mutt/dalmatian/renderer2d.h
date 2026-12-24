#pragma once

#include <memory>
#include <optional>
#include <vector>

#include "mutt/beagle/debug_draw.h"
#include "mutt/dalmatian/render_list.h"
#include "mutt/dalmatian/view.h"

namespace mutt::dalmatian {

struct RenderStatistics {
    std::size_t drawCalls = 0;
    std::size_t sprites = 0;
};

// What the light shader reads for one light.
struct LightInstance {
    Vec2 position;
    float radius = 1.0f;
    float falloff = 1.0f;
    float color[4]{};  // times the intensity
};
static_assert(sizeof(LightInstance) == 32);

// Turns render lists into draw calls. One is shared by every world.
class Renderer2D {
public:
    static Result<std::unique_ptr<Renderer2D>> create(GpuDevice& gpu);
    ~Renderer2D();
    Renderer2D(const Renderer2D&) = delete;
    Renderer2D& operator=(const Renderer2D&) = delete;

    GpuDevice& gpu() const { return gpu_; }
    // For materials that show only the shape of an image, in the colour of the tint.
    ProgramId silhouettes() const { return silhouettes_; }

    // For something whose material cannot be used.
    ProgramId missingMaterial() const { return missing_; }
    // For shaders of a game, in seconds.
    void setTime(double seconds) { time_ = seconds; }

    // For a part that is drawn without an image.
    TextureId white() const { return white_; }

    // The list must be sorted. Between beginFrame and endFrame of the device only. lights has a light texture for each
    // layer, or None for a layer that is drawn as it is. Without any, nothing is lit.
    Result<void> draw(const RenderList& list, const View& view, const RenderTarget& target, std::optional<Color> clear,
                      std::span<const TextureId> lights = {});
    // Adds up lights over a whole target, which is as wide and high as a picture of this size, but coarser.
    Result<void> drawLights(std::span<const LightInstance> lights, Color ambient, const View& view, PixelSize picture,
                            const RenderTarget& target);
    // Lines are one pixel wide.
    Result<void> drawLines(std::span<const beagle::DebugDraw::Line> lines, const View& view,
                           const RenderTarget& target);

    // Clears a whole target with one colour, and then fills its area with another.
    Result<void> fill(const RenderTarget& target, Color outside, Color inside);
    // Shows a texture in the area of a target, and clears the rest of it.
    Result<void> show(TextureId texture, Filter filter, const RenderTarget& target, Color outside);

    // Draws a whole texture with a full-screen effect in the area of a target, and keeps the rest of it.
    Result<void> apply(ProgramId effect, const ShaderUse& use, TextureId texture, const RenderTarget& target);

    // Since the last reset.
    const RenderStatistics& statistics() const { return statistics_; }
    void resetStatistics() { statistics_ = {}; }

private:
    struct FrameValues {
        float width = 0.0f;
        float height = 0.0f;
        float time = 0.0f;
        float zero = 0.0f;  // which the compiler of the shaders cannot know
        // From pixels of the target to the light texture.
        float lightScale[2]{};
        float lightOffset[2]{};
    };
    explicit Renderer2D(GpuDevice& gpu) : gpu_(gpu) {}
    FrameValues frameFor(PixelSize target) const;
    // One sprite that covers the area of a target.
    Result<void> cover(DrawCall draw, const RenderTarget& target, std::optional<Color> outside);

    GpuDevice& gpu_;
    ProgramId sprites_ = ProgramId::None;
    ProgramId litSprites_ = ProgramId::None;
    ProgramId silhouettes_ = ProgramId::None;
    ProgramId missing_ = ProgramId::None;
    ProgramId lines_ = ProgramId::None;
    ProgramId solid_ = ProgramId::None;
    ProgramId lights_ = ProgramId::None;
    TextureId white_ = TextureId::None;
    double time_ = 0.0;
    RenderStatistics statistics_;
    std::vector<SpriteInstance> instances_;
    std::vector<DrawCall> draws_;
};

}  // namespace mutt::dalmatian
