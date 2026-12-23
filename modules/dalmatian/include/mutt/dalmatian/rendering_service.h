#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "mutt/corgi/world.h"
#include "mutt/dalmatian/renderer2d.h"
#include "mutt/dalmatian/sprite_renderer.h"

namespace mutt::dalmatian {

// The "rendering" section of the project file.
struct RenderingSettings {
    float pixelsPerUnit = 32.0f;
    std::vector<std::string> layers{"default"};
};

struct CollectContext {
    // Anything outside this world area can be left out.
    Rect visible;
    // The position between the last two fixed steps. See corgi::Transform::renderMatrix.
    float alpha = 1.0f;
};

// Adds what a module draws to the render list. There is one of each kind per world.
class RenderSource {
public:
    virtual ~RenderSource() = default;
    virtual void collect(corgi::World& world, const CollectContext& context, RenderList& list) = 0;
};

// Draws one world. Not visible to scripts.
class RenderingService final : public collie::Reflected {
public:
    RenderingService(corgi::World& world, Renderer2D& renderer, const RenderingSettings& settings);

    float pixelsPerUnit() const { return settings_.pixelsPerUnit; }
    const RenderingSettings& settings() const { return settings_; }
    // The place of a layer in the drawing order. An unknown name is reported once and becomes "default".
    int layerIndex(const LayerName& layer, const corgi::Component& user) const;
    void addSource(std::unique_ptr<RenderSource> source) { sources_.push_back(std::move(source)); }
    Renderer2D& renderer() const { return renderer_; }

    // Draws everything that is visible from a view, and the debug lines on top. Between beginFrame and endFrame only.
    Result<void> draw(const View& view, const RenderTarget& target, Color background, float alpha);

    // --- Used by the systems of Dalmatian ---

    // Starts a frame and draws the world from its camera to the window.
    void drawToWindow(float alpha);
    void finish();
    // The window in this frame. Empty if nothing can be drawn. Modules that draw after the world use it.
    const std::optional<RenderTarget>& window() const { return window_; }
    // Of the last frame, or of the next one before the first.
    View lastView() const;
    PixelSize lastSize() const;

private:
    corgi::World& world_;
    Renderer2D& renderer_;
    RenderingSettings settings_;
    std::vector<std::unique_ptr<RenderSource>> sources_;
    RenderList list_;
    std::optional<RenderTarget> window_;
    bool inFrame_ = false;
    std::optional<View> view_;
    std::optional<PixelSize> size_;
    bool warnedAboutCamera_ = false;
};

}  // namespace mutt::dalmatian
