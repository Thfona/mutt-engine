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

    // The list must be sorted. Between beginFrame and endFrame of the device only.
    Result<void> draw(const RenderList& list, const View& view, const RenderTarget& target,
                      std::optional<Color> clear);
    // Lines are one pixel wide.
    Result<void> drawLines(std::span<const beagle::DebugDraw::Line> lines, const View& view,
                           const RenderTarget& target);

    // Clears a whole target with one colour, and then fills its area with another.
    Result<void> fill(const RenderTarget& target, Color outside, Color inside);
    // Shows a texture in the area of a target, and clears the rest of it.
    Result<void> show(TextureId texture, Filter filter, const RenderTarget& target, Color outside);

    // Since the last reset.
    const RenderStatistics& statistics() const { return statistics_; }
    void resetStatistics() { statistics_ = {}; }

private:
    explicit Renderer2D(GpuDevice& gpu) : gpu_(gpu) {}

    GpuDevice& gpu_;
    ProgramId sprites_ = ProgramId::None;
    ProgramId silhouettes_ = ProgramId::None;
    ProgramId lines_ = ProgramId::None;
    ProgramId solid_ = ProgramId::None;
    RenderStatistics statistics_;
    std::vector<SpriteInstance> instances_;
    std::vector<DrawCall> draws_;
};

}  // namespace mutt::dalmatian
