#pragma once

#include <array>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include "mutt/basenji/handle.h"
#include "mutt/collie/aliases.h"
#include "mutt/corgi/world.h"
#include "mutt/dalmatian/renderer2d.h"
#include "mutt/dalmatian/resolution.h"
#include "mutt/dalmatian/sprite_renderer.h"
#include "mutt/dalmatian/text.h"

namespace mutt::dalmatian {

class Camera;

// The "rendering" section of the project file.
struct RenderingSettings {
    float pixelsPerUnit = 32.0f;
    std::vector<std::string> layers{"default"};
    // The layers in which whatever is lower in the world is drawn on top. In the file, they are entries of "layers" such
    // as {"name": "world", "sort": "vertical"}.
    std::vector<std::string> verticalLayers{};
    // The layers that no light changes, from entries such as {"name": "eyes", "lit": false}.
    std::vector<std::string> unlitLayers{};
    std::optional<Resolution> resolution{};
    // For text without a font. Without one, it is the engine's own.
    labrador::AssetRef<Font> defaultFont{};
    // For characters that other fonts lack.
    std::vector<labrador::AssetRef<Font>> fallbackFonts{};
    // Old names of layers.
    collie::Aliases aliases{};
};
// Without assets, the fonts are left out.
Result<RenderingSettings> readRenderingSettings(const collie::TypeRegistry& registry, const collie::Value& section,
                                                labrador::AssetManager* assets = nullptr);

struct CollectContext {
    // Anything outside this world area can be left out.
    Rect visible;
    // The position between the last two fixed steps. See corgi::Transform::renderMatrix.
    float alpha = 1.0f;
    // Pixels on the screen that cover a world unit. 0 if only the shapes are wanted, and nothing is drawn.
    float unitPixels = 0.0f;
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
    RenderingService(corgi::World& world, Renderer2D& renderer, TextFonts& fonts, const RenderingSettings& settings);
    ~RenderingService() override;

    float pixelsPerUnit() const { return settings_.pixelsPerUnit; }
    const RenderingSettings& settings() const { return settings_; }
    // For the scene in the editor, while the settings of the project are changed.
    void setSettings(const RenderingSettings& settings);
    // The place of a layer in the drawing order. An unknown name is reported once and becomes "default".
    int layerIndex(const LayerName& layer, const corgi::Component& user) const;
    // The place of a component in the drawing order. In a layer that is sorted by height, the point decides, or the group
    // that the component belongs to.
    SortKey sortKey(const LayerName& layer, const corgi::Component& user, int order, Vec2 point, float alpha) const;
    void addSource(std::unique_ptr<RenderSource> source) { sources_.push_back(std::move(source)); }
    Renderer2D& renderer() const { return renderer_; }
    TextFonts& fonts() const { return fonts_; }

    // Draws everything that is visible from a view, and the debug lines on top. Between beginFrame and endFrame only.
    // Without a background, it is drawn over what is there.
    Result<void> draw(const View& view, const RenderTarget& target, std::optional<Color> background, float alpha);
    // The objects that draw something in a world area, from front to back. A point is an area without a size. This goes
    // by the drawn rectangles, so transparent pixels count.
    std::vector<Handle<corgi::GameObject>> drawnIn(const Rect& area, float alpha = 1.0f);
    // The corners of everything that each of these objects draws.
    std::vector<std::vector<std::array<Vec2, 4>>> drawnShapes(std::span<const Handle<corgi::GameObject>> objects,
                                                              float alpha = 1.0f);
    // The box around what these objects draw. Empty if they draw nothing.
    std::optional<Rect> drawnBounds(std::span<const Handle<corgi::GameObject>> objects, float alpha = 1.0f);

    // Takes the place of the window, for the Game view of the editor.
    void setTarget(std::optional<RenderTarget> target) { target_ = target; }

    // Without lighting, everything is drawn as if there were no lights. For the Scene view of the editor.
    void setLighting(bool on) { lighting_ = on; }

    // --- Used by the systems and the components of Dalmatian ---

    std::uint64_t nextLight() { return ++lastLight_; }

    // Without a target, this starts a frame and draws the world from its camera to the window. With one, it draws there,
    // and whoever set it begins and ends the frame.
    void drawToWindow(float alpha);
    // The game's time goes on, for shaders.
    void addTime(float seconds) { time_ += static_cast<double>(seconds); }
    void finish();
    // The picture of the game in this frame, without the bars. Empty if nothing can be drawn. Modules that draw after the
    // world use it.
    const std::optional<RenderTarget>& picture() const { return picture_; }
    // How the game fits a window of this size.
    ScreenLayout layoutFor(PixelSize window) const;
    // Of the last frame, or of the next one before the first.
    View lastView() const;
    ScreenLayout lastLayout() const;

private:
    void collect(const CollectContext& context);
    void readLayers();
    // Adds up the lights for the collected items. Returns a light texture for each layer, or None if it is not lit. Empty
    // if the world has no lights.
    Result<std::span<const TextureId>> drawLights(const View& view, const RenderTarget& target, float alpha);
    void forgetLightTextures();
    Result<void> drawLabels(const View& view, const RenderTarget& target);
    Result<void> drawWorld(float alpha);
    // Those of the camera that can be used.
    std::vector<const MaterialAsset*> usableEffects(const Camera& camera) const;
    Result<void> drawWithEffects(const std::vector<const MaterialAsset*>& effects, Color background, float alpha);
    void forgetEffectTextures();
    // Chooses where the picture is drawn, and the bars around it.
    Result<void> preparePicture(Color background);
    // Creation indices of components, which say what drew an item.
    std::unordered_map<std::uint64_t, Handle<corgi::GameObject>> owners() const;

    corgi::World& world_;
    Renderer2D& renderer_;
    TextFonts& fonts_;
    RenderingSettings settings_;
    int settingsVersion_ = 0;
    std::vector<bool> isVertical_;  // by the index of the layer
    std::vector<bool> isLit_;       // the same
    std::vector<std::unique_ptr<RenderSource>> sources_;
    RenderList list_;
    // Labels of debug drawing that were there in the last picture, because most stay the same.
    std::unordered_map<std::string, TextBlock> labels_;
    std::optional<RenderTarget> target_;
    std::optional<RenderTarget> window_;
    std::optional<RenderTarget> picture_;
    // Holds the picture in integer mode.
    TextureId small_ = TextureId::None;
    PixelSize smallSize_;
    // The picture between two effects.
    std::array<TextureId, 2> effectTextures_{};
    PixelSize effectSize_;
    // One for each group of layers that the same lights reach.
    std::array<TextureId, 4> lightTextures_{};
    PixelSize lightSize_;
    // Of the last picture. They are kept so that a frame allocates no memory.
    std::vector<LightInstance> lights_;
    std::vector<LightInstance> chosenLights_;
    std::vector<std::uint8_t> reached_;  // whether a light reaches a layer: all layers of the first light come first
    std::vector<TextureId> lightOfLayer_;
    std::uint64_t lastLight_ = 0;
    bool lighting_ = true;
    double time_ = 0.0;
    std::optional<ScreenLayout> layout_;
    bool inFrame_ = false;
    std::optional<View> view_;
    bool warnedAboutCamera_ = false;
    bool warnedAboutSize_ = false;
};

}  // namespace mutt::dalmatian
