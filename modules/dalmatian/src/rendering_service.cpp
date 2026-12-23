#include "mutt/dalmatian/rendering_service.h"

#include <algorithm>

#include "mutt/beagle/log.h"
#include "mutt/corgi/game_object.h"
#include "mutt/dalmatian/camera.h"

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
            list.add({service_.layerIndex(sprite.layerName(), sprite), sprite.order(), sprite.creationIndex()},
                     Material::of(*texture),
                     makeSprite(matrix, local, sprite.usedRegion(), texture->size(), sprite.tint(), sprite.flipX(),
                                sprite.flipY()));
        });
    }

private:
    const RenderingService& service_;
};

}  // namespace

RenderingService::RenderingService(corgi::World& world, Renderer2D& renderer, const RenderingSettings& settings)
    : world_(world), renderer_(renderer), settings_(settings) {
    addSource(std::make_unique<SpriteSource>(*this));
}

int RenderingService::layerIndex(const LayerName& layer, const corgi::Component& user) const {
    if (layer.index_ < 0) {
        const auto& layers = settings_.layers;
        auto it = std::ranges::find(layers, layer.name());
        if (it == layers.end()) {
            MUTT_LOG_ERROR("dalmatian", "\"{}\" uses the render layer \"{}\", which is not in the project file",
                           user.gameObject().name(), layer.name());
            it = std::ranges::find(layers, "default");
            it = it == layers.end() ? layers.begin() : it;
        }
        layer.index_ = static_cast<int>(it - layers.begin());
    }
    return layer.index_;
}

Result<void> RenderingService::draw(const View& view, const RenderTarget& target, Color background, float alpha) {
    list_.clear();
    const CollectContext context{view.bounds(target.size), alpha};
    for (const auto& source : sources_) {
        source->collect(world_, context, list_);
    }
    list_.sort();
    MUTT_TRY(renderer_.draw(list_, view, target, background));
    return renderer_.drawLines(world_.debugDraw().lines(), view, target);
}

void RenderingService::drawToWindow(float alpha) {
    window_.reset();
    inFrame_ = false;
    renderer_.resetStatistics();
    auto window = renderer_.gpu().beginFrame();
    if (!window) {
        beagle::logger().writeRepeating("dalmatian.frame", beagle::Severity::Error, "dalmatian", window.error().text());
        return;
    }
    inFrame_ = true;
    window_ = *window;
    if (!window_) {
        return;  // minimized
    }
    const Camera* camera = Camera::find(world_);
    if (!camera && !warnedAboutCamera_) {
        warnedAboutCamera_ = true;
        MUTT_LOG_WARN("dalmatian", "the scene has no camera, so nothing is drawn");
    }
    size_ = window_->size;
    view_ = camera ? camera->view(alpha) : View{};
    const Result<void> result =
        camera ? draw(*view_, *window_, camera->background(), alpha)
               : renderer_.draw(RenderList(), *view_, *window_, Color::black());
    if (!result) {
        beagle::logger().writeRepeating("dalmatian.draw", beagle::Severity::Error, "dalmatian", result.error().text());
    }
}

void RenderingService::finish() {
    if (!inFrame_) {
        return;
    }
    inFrame_ = false;
    window_.reset();
    if (const auto result = renderer_.gpu().endFrame(); !result) {
        beagle::logger().writeRepeating("dalmatian.frame", beagle::Severity::Error, "dalmatian", result.error().text());
    }
}

View RenderingService::lastView() const {
    if (view_) {
        return *view_;
    }
    const Camera* camera = Camera::find(world_);
    return camera ? camera->view(1.0f) : View{};
}

PixelSize RenderingService::lastSize() const { return size_.value_or(renderer_.gpu().windowSize()); }

}  // namespace mutt::dalmatian
