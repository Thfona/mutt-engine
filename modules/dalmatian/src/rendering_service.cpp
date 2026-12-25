#include "mutt/dalmatian/rendering_service.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <limits>
#include <ranges>
#include <unordered_map>
#include <utility>

#include "mutt/beagle/log.h"
#include "mutt/corgi/game_object.h"
#include "mutt/dalmatian/camera.h"
#include "mutt/dalmatian/lights.h"
#include "mutt/dalmatian/particle_emitter.h"
#include "mutt/dalmatian/sort_group.h"
#include "mutt/dalmatian/text_renderer.h"

namespace mutt::dalmatian {
namespace {

class SpriteSource final : public RenderSource {
public:
    explicit SpriteSource(const RenderingService& service) : service_(service) {}

    void collect(corgi::World& world, const CollectContext& context, RenderList& list) override {
        world.each<SpriteRenderer>([&](SpriteRenderer& sprite) {
            const Texture* texture = sprite.sprite().get();
            if (!texture) {
                return;
            }
            const Affine2 matrix = sprite.transform().renderMatrix(context.alpha);
            const Rect local = sprite.localBounds(service_.pixelsPerUnit());
            if (!context.visible.overlaps(matrix.transformBounds(local))) {
                return;
            }
            Material material = Material::of(*texture);
            sprite.materialChoice().apply(material, service_.renderer());
            list.add(service_.sortKey(sprite.layerName(), sprite, sprite.order(),
                                      matrix.transformPoint(sprite.sortOffset()), context.alpha),
                     material,
                     makeSprite(matrix, local, sprite.usedRegion(), *texture, sprite.tint(), sprite.flipX(),
                                sprite.flipY()));
        });
    }

private:
    const RenderingService& service_;
};

class TextSource final : public RenderSource {
public:
    explicit TextSource(const RenderingService& service) : service_(service) {}

    void collect(corgi::World& world, const CollectContext& context, RenderList& list) override {
        world.each<TextRenderer>([&](TextRenderer& text) {
            if (text.text().empty()) {
                return;
            }
            const Affine2 matrix = text.transform().renderMatrix(context.alpha);
            const Rect local = text.localBounds(service_.fonts());
            if (!context.visible.overlaps(matrix.transformBounds(local))) {
                return;
            }
            const SortKey key = service_.sortKey(text.layerName(), text, text.order(),
                                                 matrix.transformPoint(text.sortOffset()), context.alpha);
            if (context.unitPixels > 0.0f) {
                text.draw(service_.fonts(), service_.renderer(), key, matrix, context.unitPixels, list);
            } else {
                // The box is easier to click than single letters.
                list.add(key, {}, {matrix.xAxis * local.width, matrix.yAxis * local.height,
                                   matrix.transformPoint(local.min())});
            }
        });
    }

private:
    const RenderingService& service_;
};

std::array<Vec2, 4> cornersOf(const SpriteInstance& sprite) {
    return {sprite.position, sprite.position + sprite.xAxis, sprite.position + sprite.xAxis + sprite.yAxis,
            sprite.position + sprite.yAxis};
}

// Whether the drawn parallelogram and the area have a point in common.
bool touches(const SpriteInstance& sprite, const Rect& area) {
    const std::array<Vec2, 4> corners = cornersOf(sprite);
    const std::array<Vec2, 4> others{area.min(), Vec2{area.max().x, area.y}, area.max(), Vec2{area.x, area.max().y}};
    // Two convex shapes are apart if a line along one of their sides separates them.
    for (const Vec2 side : {Vec2{1, 0}, Vec2{0, 1}, sprite.xAxis, sprite.yAxis}) {
        const Vec2 normal{-side.y, side.x};
        const auto along = [&](Vec2 a, Vec2 b) { return dot(a, normal) < dot(b, normal); };
        const auto [low, high] = std::ranges::minmax_element(corners, along);
        const auto [otherLow, otherHigh] = std::ranges::minmax_element(others, along);
        if (dot(*high, normal) < dot(*otherLow, normal) || dot(*otherHigh, normal) < dot(*low, normal)) {
            return false;
        }
    }
    return true;
}

class ParticleSource final : public RenderSource {
public:
    explicit ParticleSource(const RenderingService& service) : service_(service) {}

    void collect(corgi::World& world, const CollectContext& context, RenderList& list) override {
        world.each<ParticleEmitter>([&](ParticleEmitter& emitter) {
            const Texture* texture = emitter.sprite().get();
            if (emitter.particleCount() == 0 || (!texture && emitter.sprite().slot())) {
                return;
            }
            const Affine2 matrix = emitter.transform().renderMatrix(context.alpha);
            sprites_.clear();
            if (!context.visible.overlaps(emitter.draw(texture, matrix, sprites_))) {
                return;
            }
            Material material = texture ? Material::of(*texture) : Material{.texture = service_.renderer().white()};
            emitter.materialChoice().apply(material, service_.renderer());
            if (emitter.blend() == Blend::Add) {
                material.blend = Blend::Add;
            }
            list.add(service_.sortKey(emitter.layerName(), emitter, emitter.order(),
                                      matrix.transformPoint(emitter.sortOffset()), context.alpha),
                     material, sprites_);
        });
    }

private:
    const RenderingService& service_;
    std::vector<SpriteInstance> sprites_;
};

struct LayerSettings {
    std::vector<std::string> vertical;
    std::vector<std::string> unlit;
};

// Leaves only the names in the list of layers, and returns what else it says about them.
Result<LayerSettings> takeLayerSettings(collie::Object& data) {
    LayerSettings settings;
    collie::Value* layers = data.find("layers");
    if (!layers || !layers->asArray()) {
        return settings;
    }
    for (collie::Value& layer : *layers->asArray()) {
        const collie::Object* object = layer.asObject();
        if (!object) {
            continue;
        }
        std::string name;
        bool vertical = false;
        bool lit = true;
        for (const auto& [key, value] : *object) {
            const std::string* text = value.asString();
            const bool* flag = value.asBool();
            if (key == "name" && text) {
                name = *text;
            } else if (key == "sort" && text && (*text == "vertical" || *text == "order")) {
                vertical = *text == "vertical";
            } else if (key == "lit" && flag) {
                lit = *flag;
            } else {
                return Error(ErrorCode::InvalidData,
                             "a layer in rendering.layers must be a name, or an object with a \"name\", a \"sort\", "
                             "which is \"order\" or \"vertical\", and \"lit\", which is true or false");
            }
        }
        if (vertical) {
            settings.vertical.push_back(name);
        }
        if (!lit) {
            settings.unlit.push_back(name);
        }
        layer = std::move(name);
    }
    return settings;
}

}  // namespace

RenderingService::RenderingService(corgi::World& world, Renderer2D& renderer, TextFonts& fonts,
                                   const RenderingSettings& settings)
    : world_(world), renderer_(renderer), fonts_(fonts), settings_(settings) {
    readLayers();
    addSource(std::make_unique<SpriteSource>(*this));
    addSource(std::make_unique<TextSource>(*this));
    addSource(std::make_unique<ParticleSource>(*this));
}

RenderingService::~RenderingService() {
    if (small_ != TextureId::None) {
        renderer_.gpu().destroyTexture(small_);
    }
    forgetEffectTextures();
    forgetLightTextures();
}

Result<RenderingSettings> readRenderingSettings(const collie::TypeRegistry& registry, const collie::Value& section,
                                                labrador::AssetManager* assets) {
    const collie::Object* object = section.asObject();
    collie::Object data = object ? *object : collie::Object();
    auto aliases = collie::takeAliases(data);
    if (!aliases) {
        return std::move(aliases).error().withContext("rendering");
    }
    MUTT_TRY_ASSIGN(LayerSettings layerSettings, takeLayerSettings(data));
    std::optional<labrador::SettingsReader> references;
    if (assets) {
        references.emplace(*assets, "the project settings");
    } else {
        data.erase("defaultFont");
        data.erase("fallbackFonts");
    }
    MUTT_TRY_ASSIGN(RenderingSettings settings,
                    collie::readStruct<RenderingSettings>(registry, object ? collie::Value(std::move(data)) : section,
                                                          "rendering", references ? &*references : nullptr));
    settings.aliases = std::move(aliases).value();
    settings.verticalLayers = std::move(layerSettings.vertical);
    settings.unlitLayers = std::move(layerSettings.unlit);
    const auto& layers = settings.layers;
    if (layers.empty()) {
        return Error(ErrorCode::InvalidData, "rendering.layers must have at least one name");
    }
    for (auto it = layers.begin(); it != layers.end(); ++it) {
        if (it->empty() || std::find(layers.begin(), it, *it) != it) {
            return Error(ErrorCode::InvalidData,
                         std::format("rendering.layers contains an empty or repeated name: \"{}\"", *it));
        }
    }
    if (settings.resolution) {
        Vec2& size = settings.resolution->size;
        size = {std::round(size.x), std::round(size.y)};
        if (size.x < 1 || size.y < 1 || size.x > 16384 || size.y > 16384) {
            return Error(ErrorCode::InvalidData, "rendering.resolution.size must be from 1 to 16384 pixels");
        }
    }
    if (auto checked = collie::checkAliases(settings.aliases, layers); !checked) {
        return std::move(checked).error().withContext("rendering");
    }
    return settings;
}

void RenderingService::setSettings(const RenderingSettings& settings) {
    settings_ = settings;
    ++settingsVersion_;
    readLayers();
}

void RenderingService::readLayers() {
    isVertical_.clear();
    isLit_.clear();
    for (const std::string& layer : settings_.layers) {
        isVertical_.push_back(std::ranges::find(settings_.verticalLayers, layer) != settings_.verticalLayers.end());
        isLit_.push_back(std::ranges::find(settings_.unlitLayers, layer) == settings_.unlitLayers.end());
    }
}

SortKey RenderingService::sortKey(const LayerName& layer, const corgi::Component& user, int order, Vec2 point,
                                  float alpha) const {
    SortKey key{.layer = layerIndex(layer, user), .order = order, .creation = user.creationIndex()};
    if (!isVertical_[static_cast<std::size_t>(key.layer)]) {
        return key;
    }
    key.item = key.creation;
    if (const SortGroup* group = SortGroup::of(user)) {
        point = group->transform().renderMatrix(alpha).transformPoint(group->sortOffset());
        key.item = group->creationIndex();
        key.orderInItem = order;
        key.order = group->order();
    }
    key.depth = depthAt(point);
    return key;
}

int RenderingService::layerIndex(const LayerName& layer, const corgi::Component& user) const {
    if (layer.index_ < 0 || layer.settingsVersion_ != settingsVersion_) {
        const auto& layers = settings_.layers;
        auto it = std::ranges::find(layers, collie::currentName(settings_.aliases, layer.name()));
        if (it == layers.end()) {
            MUTT_LOG_ERROR("dalmatian", "\"{}\" uses the render layer \"{}\", which is not in the project file",
                           user.gameObject().name(), layer.name());
            it = std::ranges::find(layers, "default");
            it = it == layers.end() ? layers.begin() : it;
        }
        layer.index_ = static_cast<int>(it - layers.begin());
        layer.settingsVersion_ = settingsVersion_;
    }
    return layer.index_;
}

void RenderingService::collect(const CollectContext& context) {
    list_.clear();
    for (const auto& source : sources_) {
        source->collect(world_, context, list_);
    }
    list_.sort();
}

std::unordered_map<std::uint64_t, Handle<corgi::GameObject>> RenderingService::owners() const {
    std::unordered_map<std::uint64_t, Handle<corgi::GameObject>> result;
    for (const auto& scene : world_.scenes()) {
        for (const auto& root : scene->roots()) {
            forEachInTree(*root, [&](corgi::GameObject& object) {
                for (const corgi::Component* component : object.allComponents()) {
                    result.emplace(component->creationIndex(), object.handle());
                }
            });
        }
    }
    return result;
}

std::vector<std::vector<std::array<Vec2, 4>>> RenderingService::drawnShapes(
    std::span<const Handle<corgi::GameObject>> objects, float alpha) {
    constexpr float limit = 1e30f;
    std::unordered_map<std::uint64_t, std::size_t> wanted;
    for (std::size_t i = 0; i < objects.size(); ++i) {
        if (const corgi::GameObject* object = world_.find(objects[i])) {
            for (const corgi::Component* component : object->allComponents()) {
                wanted.emplace(component->creationIndex(), i);
            }
        }
    }
    std::vector<std::vector<std::array<Vec2, 4>>> shapes(objects.size());
    if (wanted.empty()) {
        return shapes;
    }
    collect({{-limit, -limit, 2 * limit, 2 * limit}, alpha});
    for (const RenderItem& item : list_.items()) {
        if (const auto found = wanted.find(item.key.creation); found != wanted.end()) {
            for (const SpriteInstance& sprite : list_.instances().subspan(item.first, item.count)) {
                shapes[found->second].push_back(cornersOf(sprite));
            }
        }
    }
    return shapes;
}

std::optional<Rect> RenderingService::drawnBounds(std::span<const Handle<corgi::GameObject>> objects, float alpha) {
    constexpr float limit = std::numeric_limits<float>::max();
    Vec2 low{limit, limit};
    Vec2 high{-limit, -limit};
    for (const auto& shapes : drawnShapes(objects, alpha)) {
        for (const auto& corners : shapes) {
            for (const Vec2 corner : corners) {
                low = {std::min(low.x, corner.x), std::min(low.y, corner.y)};
                high = {std::max(high.x, corner.x), std::max(high.y, corner.y)};
            }
        }
    }
    return low.x <= high.x ? std::optional(Rect{low.x, low.y, high.x - low.x, high.y - low.y}) : std::nullopt;
}

std::vector<Handle<corgi::GameObject>> RenderingService::drawnIn(const Rect& area, float alpha) {
    // Sources may leave out what only touches the area, so they are asked for a little more.
    const float margin = 1e-3f + 1e-5f * std::max(length(area.min()), length(area.max()));
    collect({{area.x - margin, area.y - margin, area.width + 2 * margin, area.height + 2 * margin}, alpha});

    if (list_.items().empty()) {
        return {};
    }
    const auto owners = this->owners();
    std::vector<Handle<corgi::GameObject>> result;
    for (const RenderItem& item : std::views::reverse(list_.items())) {
        const auto sprites = list_.instances().subspan(item.first, item.count);
        const auto owner = owners.find(item.key.creation);
        if (owner != owners.end() && std::ranges::find(result, owner->second) == result.end() &&
            std::ranges::any_of(sprites, [&](const SpriteInstance& sprite) { return touches(sprite, area); })) {
            result.push_back(owner->second);
        }
    }
    return result;
}

Result<void> RenderingService::draw(const View& view, const RenderTarget& target, std::optional<Color> background,
                                    float alpha) {
    fonts_.closeUnused();
    renderer_.setTime(time_);
    collect({view.bounds(target.size), alpha, static_cast<float>(target.size.height) / view.height});
    MUTT_TRY_ASSIGN(const std::span<const TextureId> lights, drawLights(view, target, alpha));
    MUTT_TRY(renderer_.draw(list_, view, target, background, lights));
    MUTT_TRY(renderer_.drawLines(world_.debugDraw().lines(), view, target));
    return drawLabels(view, target);
}

void RenderingService::forgetLightTextures() {
    for (TextureId& texture : lightTextures_) {
        if (texture != TextureId::None) {
            renderer_.gpu().destroyTexture(std::exchange(texture, TextureId::None));
        }
    }
}

Result<std::span<const TextureId>> RenderingService::drawLights(const View& view, const RenderTarget& target,
                                                                float alpha) {
    const std::size_t layerCount = settings_.layers.size();
    const AmbientLight* ambient = nullptr;
    bool hasLights = false;
    lights_.clear();
    reached_.clear();
    lightOfLayer_.clear();
    if (lighting_) {
        world_.each<AmbientLight>([&](const AmbientLight& light) {
            const auto rank = [](const AmbientLight& one) { return std::pair(one.enabledAs(), one.creationIndex()); };
            ambient = !ambient || rank(*ambient) < rank(light) ? &light : ambient;
        });
        const Rect visible = view.bounds(target.size);
        world_.each<PointLight>([&](const PointLight& light) {
            hasLights = true;
            const Vec2 center = light.transform().renderMatrix(alpha).translation;
            const float radius = light.radius();
            const float strength = light.intensity() * light.color().a;
            if (radius <= 0.0f || strength <= 0.0f ||
                !visible.overlaps({center.x - radius, center.y - radius, 2 * radius, 2 * radius})) {
                return;
            }
            const Color color = light.color();
            lights_.push_back({center, radius, light.falloff(),
                               {color.r * strength, color.g * strength, color.b * strength, 0.0f}});
            const std::size_t first = reached_.size();
            reached_.resize(first + layerCount, light.layerNames().empty() ? 1 : 0);
            for (const LayerName& layer : light.layerNames()) {
                reached_[first + static_cast<std::size_t>(layerIndex(layer, light))] = 1;
            }
        });
    }
    if (!ambient && !hasLights) {
        forgetLightTextures();
        return std::span<const TextureId>();
    }
    const PixelSize size{(target.size.width + 1) / 2, (target.size.height + 1) / 2};
    if (lightSize_ != size) {
        forgetLightTextures();
        lightSize_ = size;
    }
    Color base = Color::black();
    if (ambient) {
        const Color color = ambient->color();
        const float strength = ambient->intensity() * color.a;
        base = {color.r * strength, color.g * strength, color.b * strength, 1.0f};
    }

    lightOfLayer_.resize(layerCount, TextureId::None);
    std::array<std::size_t, std::tuple_size_v<decltype(lightTextures_)>> firstLayers{};  // of each texture in use
    std::size_t used = 0;
    int last = -1;
    for (const RenderItem& item : list_.items()) {
        if (item.key.layer == last) {
            continue;
        }
        last = item.key.layer;
        const auto layer = static_cast<std::size_t>(last);
        if (!isLit_[layer]) {
            continue;
        }
        const auto hasSameLights = [&](std::size_t other) {
            for (std::size_t i = 0; i < reached_.size(); i += layerCount) {
                if (reached_[i + layer] != reached_[i + other]) {
                    return false;
                }
            }
            return true;
        };
        std::size_t index = 0;
        while (index < used && !hasSameLights(firstLayers[index])) {
            ++index;
        }
        if (index == lightTextures_.size()) {
            beagle::logger().writeRepeating(
                "dalmatian.lights", beagle::Severity::Error, "dalmatian",
                std::format("the lights reach the layers in more than {} different ways, so \"{}\" has the light of "
                            "another layer", lightTextures_.size(), settings_.layers[layer]));
            index = 0;
        } else if (index == used) {
            TextureId& texture = lightTextures_[index];
            if (texture == TextureId::None) {
                MUTT_TRY_ASSIGN(texture, renderer_.gpu().createTexture(
                                             {.size = size, .format = TextureFormat::Rgba16Float, .target = true}));
            }
            chosenLights_.clear();
            for (std::size_t i = 0; i < lights_.size(); ++i) {
                if (reached_[i * layerCount + layer]) {
                    chosenLights_.push_back(lights_[i]);
                }
            }
            MUTT_TRY(renderer_.drawLights(chosenLights_, base, view, target.size,
                                          {texture, size, TextureFormat::Rgba16Float}));
            firstLayers[used++] = layer;
        }
        lightOfLayer_[layer] = lightTextures_[index];
    }
    return std::span<const TextureId>(lightOfLayer_);
}

Result<void> RenderingService::drawLabels(const View& view, const RenderTarget& target) {
    constexpr float linePixels = 16.0f;
    const auto labels = world_.debugDraw().labels();
    std::erase_if(labels_, [&](const auto& entry) {
        return std::ranges::none_of(labels, [&](const auto& label) { return label.text == entry.first; });
    });
    if (labels.empty()) {
        return {};
    }
    list_.clear();
    const float unit = view.height * linePixels / static_cast<float>(target.size.height);
    std::uint64_t number = 0;
    for (const beagle::DebugDraw::Label& label : labels) {
        TextBlock& block = labels_[label.text];
        block.setText(label.text);
        block.add(fonts_,
                  {.key = {.creation = number++},
                   .matrix = Affine2::fromTransform(label.position, toRadians(view.rotation), {unit, unit}),
                   .color = label.color,
                   .linePixels = linePixels},
                  list_);
    }
    return renderer_.draw(list_, view, target, std::nullopt);
}

ScreenLayout RenderingService::layoutFor(PixelSize window) const {
    return dalmatian::layoutFor(settings_.resolution, window, settings_.pixelsPerUnit);
}

Result<void> RenderingService::preparePicture(Color background) {
    picture_ = window_;
    if (!layout_->pixelUnits) {
        picture_->size = layout_->picture;
        picture_->left = static_cast<int>(layout_->area.x);
        picture_->top = static_cast<int>(layout_->area.y);
        // Clearing knows no area, so the background is drawn when there are bars.
        return layout_->hasBars() ? renderer_.fill(*picture_, settings_.resolution->barColor, background)
                                  : Result<void>();
    }
    if (small_ == TextureId::None || smallSize_ != layout_->picture) {
        if (small_ != TextureId::None) {
            renderer_.gpu().destroyTexture(std::exchange(small_, TextureId::None));
        }
        MUTT_TRY_ASSIGN(small_, renderer_.gpu().createTexture({.size = layout_->picture, .target = true}));
        smallSize_ = layout_->picture;
    }
    picture_ = RenderTarget{small_, smallSize_, TextureFormat::Rgba8};
    if (layout_->area.width < static_cast<float>(smallSize_.width) && !warnedAboutSize_) {
        warnedAboutSize_ = true;
        MUTT_LOG_WARN("dalmatian", "the window is smaller than the resolution of the game, so its pixels differ in size");
    }
    return {};
}

void RenderingService::forgetEffectTextures() {
    for (TextureId& texture : effectTextures_) {
        if (texture != TextureId::None) {
            renderer_.gpu().destroyTexture(std::exchange(texture, TextureId::None));
        }
    }
}

std::vector<const MaterialAsset*> RenderingService::usableEffects(const Camera& camera) const {
    std::vector<const MaterialAsset*> effects;
    for (const auto& effect : camera.effects()) {
        const Shader* shader = effect ? effect->shader() : nullptr;
        if (shader && shader->inputs().kind == ShaderKind::Screen) {
            effects.push_back(effect.get());
        } else if (shader) {
            beagle::logger().writeRepeating("dalmatian.effect." + effect.path(), beagle::Severity::Error, "dalmatian",
                                            effect.path() + " is made for sprites, so it is no full-screen effect");
        }
    }
    return effects;
}

Result<void> RenderingService::drawWithEffects(const std::vector<const MaterialAsset*>& effects, Color background,
                                               float alpha) {
    if (effectSize_ != picture_->size) {
        forgetEffectTextures();
        effectSize_ = picture_->size;
    }
    // The picture goes back and forth between two textures, and the last effect draws it where it belongs.
    for (std::size_t i = 0; i < std::min<std::size_t>(effects.size(), effectTextures_.size()); ++i) {
        if (effectTextures_[i] == TextureId::None) {
            MUTT_TRY_ASSIGN(effectTextures_[i], renderer_.gpu().createTexture({.size = effectSize_, .target = true}));
        }
    }
    MUTT_TRY(draw(*view_, {effectTextures_[0], effectSize_}, background, alpha));
    for (std::size_t i = 0; i < effects.size(); ++i) {
        const bool isLast = i + 1 == effects.size();
        const RenderTarget target =
            isLast ? *picture_ : RenderTarget{effectTextures_[(i + 1) % effectTextures_.size()], effectSize_};
        MUTT_TRY(renderer_.apply(effects[i]->shader()->program(), effects[i]->use(),
                                 effectTextures_[i % effectTextures_.size()], target));
    }
    return {};
}

Result<void> RenderingService::drawWorld(float alpha) {
    const Camera* camera = Camera::find(world_);
    if (!camera && !warnedAboutCamera_) {
        warnedAboutCamera_ = true;
        MUTT_LOG_WARN("dalmatian", "the scene has no camera, so nothing is drawn");
    }
    layout_ = layoutFor(window_->size);
    view_ = camera ? camera->view(alpha, *layout_) : View{};
    const Color background = camera ? camera->background() : Color::black();
    if (auto prepared = preparePicture(background); !prepared) {
        picture_.reset();
        return prepared;
    }
    if (camera) {
        if (const auto effects = usableEffects(*camera); !effects.empty()) {
            return drawWithEffects(effects, background, alpha);
        }
    }
    forgetEffectTextures();
    const bool isFilled = layout_->hasBars() && !layout_->pixelUnits;
    const std::optional<Color> clear = isFilled ? std::nullopt : std::optional(background);
    return camera ? draw(*view_, *picture_, clear, alpha) : renderer_.draw(RenderList(), *view_, *picture_, clear);
}

void RenderingService::drawToWindow(float alpha) {
    window_.reset();
    picture_.reset();
    inFrame_ = false;
    renderer_.resetStatistics();
    if (target_) {
        window_ = target_;
    } else {
        auto window = renderer_.gpu().beginFrame();
        if (!window) {
            beagle::logger().writeRepeating("dalmatian.frame", beagle::Severity::Error, "dalmatian",
                                            window.error().text());
            return;
        }
        inFrame_ = true;
        window_ = *window;
    }
    if (!window_) {
        return;  // minimized
    }
    if (const auto result = drawWorld(alpha); !result) {
        beagle::logger().writeRepeating("dalmatian.draw", beagle::Severity::Error, "dalmatian", result.error().text());
    }
}

void RenderingService::finish() {
    if (picture_ && picture_->texture == small_ && small_ != TextureId::None) {
        RenderTarget area = *window_;
        area.size = {static_cast<int>(layout_->area.width), static_cast<int>(layout_->area.height)};
        area.left = static_cast<int>(layout_->area.x);
        area.top = static_cast<int>(layout_->area.y);
        const Filter filter = area.size.width < smallSize_.width ? Filter::Linear : Filter::Nearest;
        const Color bars = settings_.resolution ? settings_.resolution->barColor : Color::black();
        if (const auto result = renderer_.show(small_, filter, area, bars); !result) {
            beagle::logger().writeRepeating("dalmatian.draw", beagle::Severity::Error, "dalmatian",
                                            result.error().text());
        }
    }
    window_.reset();
    picture_.reset();
    if (!inFrame_) {
        return;
    }
    inFrame_ = false;
    if (const auto result = renderer_.gpu().endFrame(); !result) {
        beagle::logger().writeRepeating("dalmatian.frame", beagle::Severity::Error, "dalmatian", result.error().text());
    }
}

View RenderingService::lastView() const {
    if (view_) {
        return *view_;
    }
    const Camera* camera = Camera::find(world_);
    return camera ? camera->view(1.0f, lastLayout()) : View{};
}

ScreenLayout RenderingService::lastLayout() const {
    return layout_ ? *layout_ : layoutFor(target_ ? target_->size : renderer_.gpu().windowSize());
}

}  // namespace mutt::dalmatian
