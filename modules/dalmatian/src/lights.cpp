#include "mutt/dalmatian/lights.h"

#include "mutt/corgi/game_object.h"
#include "mutt/corgi/world.h"
#include "mutt/dalmatian/rendering_service.h"

namespace mutt::dalmatian {

void AmbientLight::OnEnable() { enabledAs_ = world().service<RenderingService>()->nextLight(); }

std::vector<std::string> PointLight::layers() const {
    std::vector<std::string> names;
    for (const LayerName& layer : layers_) {
        names.push_back(layer.name());
    }
    return names;
}

void PointLight::setLayers(const std::vector<std::string>& layers) {
    layers_.clear();
    for (const std::string& name : layers) {
        layers_.emplace_back().set(name);
    }
}

}  // namespace mutt::dalmatian
