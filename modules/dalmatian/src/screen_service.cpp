#include "mutt/dalmatian/screen_service.h"

#include "mutt/dalmatian/camera.h"

namespace mutt::dalmatian {

Handle<corgi::Component> ScreenService::camera() const {
    const Camera* camera = Camera::find(world_);
    return camera ? camera->handle() : Handle<corgi::Component>{};
}

Vec2 ScreenService::size() const {
    const PixelSize size = rendering_.lastSize();
    return {static_cast<float>(size.width), static_cast<float>(size.height)};
}

Vec2 ScreenService::toWorld(Vec2 screen) const {
    return rendering_.lastView().toWorld(screen, rendering_.lastSize());
}

Vec2 ScreenService::fromWorld(Vec2 world) const {
    return rendering_.lastView().toScreen(world, rendering_.lastSize());
}

}  // namespace mutt::dalmatian
