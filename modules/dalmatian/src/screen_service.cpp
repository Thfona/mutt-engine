#include "mutt/dalmatian/screen_service.h"

#include "mutt/dalmatian/camera.h"

namespace mutt::dalmatian {

Handle<corgi::Component> ScreenService::camera() const {
    const Camera* camera = Camera::find(world_);
    return camera ? camera->handle() : Handle<corgi::Component>{};
}

Vec2 ScreenService::size() const {
    const PixelSize size = rendering_.lastLayout().window;
    return {static_cast<float>(size.width), static_cast<float>(size.height)};
}

Rect ScreenService::area() const { return rendering_.lastLayout().area; }

Vec2 ScreenService::toWorld(Vec2 screen) const {
    const ScreenLayout layout = rendering_.lastLayout();
    return rendering_.lastView().toWorld(layout.toPicture(screen), layout.picture);
}

Vec2 ScreenService::fromWorld(Vec2 world) const {
    const ScreenLayout layout = rendering_.lastLayout();
    return layout.toWindow(rendering_.lastView().toScreen(world, layout.picture));
}

}  // namespace mutt::dalmatian
