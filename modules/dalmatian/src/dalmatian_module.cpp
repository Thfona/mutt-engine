#include "mutt/dalmatian/dalmatian_module.h"

#include <cstdint>
#include <algorithm>
#include <format>
#include <utility>

#include "font_library.h"
#include "mutt/beagle/statistics.h"
#include "mutt/collie/serialize.h"
#include "mutt/corgi/game_object.h"
#include "mutt/dalmatian/camera.h"
#include "mutt/dalmatian/screen_service.h"
#include "mutt/dalmatian/sort_group.h"
#include "mutt/dalmatian/text_renderer.h"

namespace mutt::dalmatian {
namespace {

using collie::Attr;
using corgi::Phase;

class CameraSystem final : public corgi::System {
public:
    Phase phase() const override { return Phase::Camera; }
    void run(corgi::World& world, const corgi::FrameTime& time) override {
        // Cameras that stay when the scene changes.
        const bool isNewScene = std::exchange(sceneChanges_, world.sceneChanges()) != world.sceneChanges();
        world.each<Camera>([&](Camera& camera) {
            if (isNewScene) {
                camera.snap();
            }
            const corgi::GameObject* target = world.find(camera.follow());
            camera.updateFollow(time.alpha, target ? time.deltaFor(*target) : time.delta);
        });
    }

private:
    std::uint64_t sceneChanges_ = 0;
};

class RenderSystem final : public corgi::System {
public:
    explicit RenderSystem(std::weak_ptr<TexturePacker> packer) : packer_(std::move(packer)) {}
    Phase phase() const override { return Phase::Render; }
    void run(corgi::World& world, const corgi::FrameTime& time) override {
        auto& rendering = *world.service<RenderingService>();
        rendering.addTime(time.delta);
        rendering.drawToWindow(time.alpha);
        if (const auto packer = packer_.lock()) {
            MUTT_STAT_LEVEL("dalmatian/texturePages", packer->pageCount());
        }
    }

private:
    std::weak_ptr<TexturePacker> packer_;
};

// Others can draw on top of the world before this.
class FinishSystem final : public corgi::System {
public:
    Phase phase() const override { return Phase::Render; }
    int order() const override { return 1000; }
    void run(corgi::World& world, const corgi::FrameTime&) override { world.service<RenderingService>()->finish(); }
};

}  // namespace

DalmatianModule::DalmatianModule(GpuDevice& gpu) : gpu_(gpu), fontLibrary_(std::make_shared<FontLibrary>()) {}

DalmatianModule::~DalmatianModule() = default;

void DalmatianModule::registerTypes(collie::TypeRegistry& registry) {
    registry_ = &registry;
    registry.enum_<ResolutionMode>("ResolutionMode")
        .description("How a game fits the shape of the window.")
        .value("expand", ResolutionMode::Expand)
        .value("letterbox", ResolutionMode::Letterbox)
        .value("integer", ResolutionMode::Integer);
    registry.struct_<Resolution>("Resolution")
        .description("The shape and size that a game is made for.")
        .property("size", &Resolution::size, Attr::tooltip("Width and height in pixels"))
        .property("mode", &Resolution::mode,
                  Attr::tooltip("expand shows more of the world in other shapes. letterbox adds bars. integer is for "
                                "pixel art: it draws at this size and enlarges by whole numbers"))
        .property("barColor", &Resolution::barColor, Attr::tooltip("Colour of the bars beside the game"));
    registry.struct_<RenderingSettings>("RenderingSettings")
        .description("The \"rendering\" section of the project file.")
        .property("pixelsPerUnit", &RenderingSettings::pixelsPerUnit, Attr::min(0.01), Attr::max(100000),
                  Attr::tooltip("Pixels of an image that cover one world unit"))
        .property("layers", &RenderingSettings::layers, Attr::tooltip("Names of the layers, from back to front"))
        .property("resolution", &RenderingSettings::resolution,
                  Attr::tooltip("Without one, a camera shows its height in every window"))
        .property("defaultFont", &RenderingSettings::defaultFont, Attr::tooltip("For text without a font of its own"))
        .property("fallbackFonts", &RenderingSettings::fallbackFonts,
                  Attr::tooltip("Fonts to try, in this order, for characters that other fonts lack"));

    registry.enum_<Filter>("TextureFilter")
        .description("How an image is enlarged and reduced.")
        .value("nearest", Filter::Nearest)
        .value("linear", Filter::Linear);
    registry.enum_<Wrap>("TextureWrap")
        .description("What is drawn outside an image.")
        .value("clamp", Wrap::Clamp)
        .value("repeat", Wrap::Repeat);
    registry.struct_<TextureSettings>("TextureSettings")
        .description("Import settings of an image.")
        .property("filter", &TextureSettings::filter, Attr::tooltip("nearest keeps the pixels of pixel art sharp"))
        .property("wrap", &TextureSettings::wrap, Attr::tooltip("Only an image that repeats can be drawn beyond its edges"))
        .property("pack", &TextureSettings::pack,
                  Attr::tooltip("Lets a small image share a texture with others, which draws faster"));

    registry.struct_<FontSettings>("FontSettings")
        .description("Import settings of a font.")
        .property("fallbacks", &FontSettings::fallbacks,
                  Attr::tooltip("Fonts to try, in this order, for characters that this font lacks"))
        .property("pixelSize", &FontSettings::pixelSize, Attr::min(0), Attr::max(512),
                  Attr::tooltip("0 draws sharp text at any scale. Pixel fonts need the size they were made for, which is "
                                "then scaled"))
        .property("filter", &FontSettings::filter, Attr::tooltip("nearest keeps the pixels of pixel fonts sharp"));

    registry.component<SpriteRenderer>("SpriteRenderer")
        .category("Rendering")
        .description("Draws an image.")
        .property("sprite", &SpriteRenderer::sprite, &SpriteRenderer::setSprite, Attr::tooltip("The image to draw"))
        .property("region", &SpriteRenderer::region, &SpriteRenderer::setRegion,
                  Attr::tooltip("Part of the image, in pixels from its top left. The whole image if empty"))
        .property("tint", &SpriteRenderer::tint, &SpriteRenderer::setTint,
                  Attr::tooltip("The image is multiplied by this colour"))
        .property("flipX", &SpriteRenderer::flipX, &SpriteRenderer::setFlipX, Attr::tooltip("Mirrors left and right"))
        .property("flipY", &SpriteRenderer::flipY, &SpriteRenderer::setFlipY, Attr::tooltip("Mirrors top and bottom"))
        .property("pivot", &SpriteRenderer::pivot, &SpriteRenderer::setPivot,
                  Attr::tooltip("The point at the position of the object. [0, 0] is the bottom left"))
        .property("layer", &SpriteRenderer::layer, &SpriteRenderer::setLayer, Attr::tooltip("A render layer"), Attr::choices("renderLayers"))
        .property("order", &SpriteRenderer::order, &SpriteRenderer::setOrder,
                  Attr::tooltip("Higher values are drawn on top within a layer"))
        .property("sortOffset", &SpriteRenderer::sortOffset, &SpriteRenderer::setSortOffset,
                  Attr::tooltip("From the position to the foot, in a layer that is sorted by height"))
        .property("material", &SpriteRenderer::material, &SpriteRenderer::setMaterial,
                  Attr::tooltip("Draws with a shader of the project"))
        .method("setValue",
                [](SpriteRenderer& component, const std::string& name, const collie::PlainValue& value) {
                    return component.setValue(name, value.value);
                },
                {"name", "value"},
                "Changes a value of the material for this component only: a number, a Vec2, a Color, or a list of up to "
                "four numbers.")
        .method("clearValues", &SpriteRenderer::clearValues, {}, "Goes back to the values of the material.");

    registry.enum_<TextAlign>("TextAlign")
        .description("The side on which the lines of a text are even.")
        .value("left", TextAlign::Left)
        .value("center", TextAlign::Center)
        .value("right", TextAlign::Right);
    registry.component<TextRenderer>("TextRenderer")
        .category("Rendering")
        .description("Draws text in the world.")
        .property("text", &TextRenderer::text, &TextRenderer::setText, Attr::multiline(), Attr::tooltip("The text to draw"))
        .property("font", &TextRenderer::font, &TextRenderer::setFont,
                  Attr::tooltip("The default font of the project if empty"))
        .property("size", &TextRenderer::size, &TextRenderer::setSize, Attr::min(0.001), Attr::max(1e6),
                  Attr::tooltip("Height of a line in world units"))
        .property("color", &TextRenderer::color, &TextRenderer::setColor)
        .property("align", &TextRenderer::align, &TextRenderer::setAlign, Attr::tooltip("The side on which lines are even"))
        .property("wrapWidth", &TextRenderer::wrapWidth, &TextRenderer::setWrapWidth, Attr::min(0),
                  Attr::tooltip("Lines are broken to fit this width in world units. 0 does not break them"))
        .property("pivot", &TextRenderer::pivot, &TextRenderer::setPivot,
                  Attr::tooltip("The point at the position of the object. [0, 0] is the bottom left"))
        .property("layer", &TextRenderer::layer, &TextRenderer::setLayer, Attr::tooltip("A render layer"), Attr::choices("renderLayers"))
        .property("order", &TextRenderer::order, &TextRenderer::setOrder,
                  Attr::tooltip("Higher values are drawn on top within a layer"))
        .property("sortOffset", &TextRenderer::sortOffset, &TextRenderer::setSortOffset,
                  Attr::tooltip("From the position to the foot, in a layer that is sorted by height"))
        .property("material", &TextRenderer::material, &TextRenderer::setMaterial,
                  Attr::tooltip("Draws with a shader of the project"))
        .method("setValue",
                [](TextRenderer& component, const std::string& name, const collie::PlainValue& value) {
                    return component.setValue(name, value.value);
                },
                {"name", "value"},
                "Changes a value of the material for this component only: a number, a Vec2, a Color, or a list of up to "
                "four numbers.")
        .method("clearValues", &TextRenderer::clearValues, {}, "Goes back to the values of the material.");

    registry.component<SortGroup>("SortGroup")
        .category("Rendering")
        .description("Sorts everything that this object and the objects below draw as one figure, in a layer that is "
                     "sorted by height.")
        .property("order", &SortGroup::order, &SortGroup::setOrder,
                  Attr::tooltip("Higher values are drawn on top within a layer"))
        .property("sortOffset", &SortGroup::sortOffset, &SortGroup::setSortOffset,
                  Attr::tooltip("From the position to the foot, in a layer that is sorted by height"));

    registry.component<Camera>("Camera")
        .category("Rendering")
        .description("Shows a part of the world.")
        .property("height", &Camera::height, &Camera::setHeight, Attr::min(0.001), Attr::max(1e6),
                  Attr::tooltip("World units visible vertically"))
        .property("zoom", &Camera::zoom, &Camera::setZoom, Attr::min(0.001), Attr::max(1000),
                  Attr::tooltip("2 shows half the height"))
        .property("background", &Camera::background, &Camera::setBackground)
        .property("priority", &Camera::priority, &Camera::setPriority,
                  Attr::tooltip("The active camera with the highest value is used"))
        .property("follow", &Camera::follow, &Camera::setFollow, Attr::tooltip("GameObject to follow"))
        .property("followOffset", &Camera::followOffset, &Camera::setFollowOffset,
                  Attr::tooltip("Added to the position of the target"))
        .property("smoothTime", &Camera::smoothTime, &Camera::setSmoothTime, Attr::min(0), Attr::max(60),
                  Attr::tooltip("Seconds to cover about 63% of the distance to the target. 0 follows exactly"))
        .property("deadZone", &Camera::deadZone, &Camera::setDeadZone, Attr::min(0),
                  Attr::tooltip("Size of the area in which the target moves without moving the camera"))
        .property("bounds", &Camera::bounds, &Camera::setBounds,
                  Attr::tooltip("The view stays inside this area of the world. No limit if empty"))
        .property("effects", &Camera::effects, &Camera::setEffects,
                  Attr::tooltip("Materials that change the whole picture of the world, in this order"))
        .method("snap", &Camera::snap, {}, "Jumps to the target instead of moving there smoothly.");

    registry.service<ScreenService>("Screen")
        .description("The camera in use and the window. Positions are pixels from the top left, with Y down.")
        .method("camera", &ScreenService::camera, {}, "The camera in use, or nil.")
        .method("size", &ScreenService::size, {}, "The size of the window in pixels.")
        .method("area", &ScreenService::area, {},
                "The part of the window that shows the game, without the bars. Its y is the top edge.")
        .method("toWorld", &ScreenService::toWorld, {"point"},
                "The world position of a screen position, as seen in the last frame.")
        .method("fromWorld", &ScreenService::fromWorld, {"point"},
                "The screen position of a world position, as seen in the last frame.");
}

void DalmatianModule::registerLoaders(labrador::AssetManager& assets) {
    auto loader = std::make_unique<TextureLoader>(gpu_, *registry_);
    packer_ = loader->packer();
    assets.addLoader<Texture>("texture", {".png"}, std::move(loader), "TextureSettings");
    assets.addLoader<Font>("font", {".ttf", ".otf"}, std::make_unique<FontLoader>(fontLibrary_, *registry_),
                           "FontSettings");
    assets.addLoader<Shader>("shader", {".hlsl"}, std::make_unique<ShaderLoader>(gpu_, assets.files()));
    assets.addLoader<ShaderInclude>("shaderInclude", {".hlsli"}, std::make_unique<ShaderIncludeLoader>());
    assets.addLoader<MaterialAsset>("material", {".material"}, std::make_unique<MaterialLoader>(gpu_));
    assets_ = &assets;
}

Result<void> DalmatianModule::configure(const collie::Value& section) {
    MUTT_TRY_ASSIGN(settings_, readRenderingSettings(*registry_, section, assets_));
    // Worlds hold on to it when the settings change.
    if (!renderer_) {
        MUTT_TRY_ASSIGN(renderer_, Renderer2D::create(gpu_));
    }
    if (!fonts_) {
        MUTT_TRY_ASSIGN(fonts_, TextFonts::create(gpu_, fontLibrary_));
    }
    fonts_->setDefaults(settings_.defaultFont, settings_.fallbackFonts);
    return {};
}

void DalmatianModule::addSystems(corgi::World& world) {
    auto& rendering = world.addService<RenderingService>(world, *renderer_, *fonts_, settings_);
    world.addService<ScreenService>(world, rendering);
    world.addSystem<CameraSystem>();
    world.addSystem<RenderSystem>(packer_);
    world.addSystem<FinishSystem>();
}

void DalmatianModule::shutdown() {
    fonts_.reset();
    renderer_.reset();
    settings_ = {};
    assets_ = nullptr;
}

}  // namespace mutt::dalmatian
