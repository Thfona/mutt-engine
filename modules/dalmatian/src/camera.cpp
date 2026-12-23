#include "mutt/dalmatian/camera.h"

#include "mutt/corgi/game_object.h"
#include "mutt/corgi/world.h"

namespace mutt::dalmatian {

View Camera::view(float alpha) const {
    return {.position = transform().renderMatrix(alpha).translation, .height = height_};
}

void Camera::updateFollow(float alpha) {
    if (const corgi::GameObject* target = world().find(follow_)) {
        const Vec2 position = target->transform().renderMatrix(alpha).translation + followOffset_;
        transform().setWorldPose({position, transform().worldRotation()});
    }
}

Camera* Camera::find(corgi::World& world) {
    Camera* best = nullptr;
    world.each<Camera>([&](Camera& camera) {
        if (!best || camera.priority() > best->priority()) {
            best = &camera;
        }
    });
    return best;
}

}  // namespace mutt::dalmatian
