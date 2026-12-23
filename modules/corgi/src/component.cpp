#include "mutt/corgi/component.h"

#include "mutt/corgi/game_object.h"
#include "mutt/corgi/world.h"

namespace mutt::corgi {

Component::~Component() = default;

Transform& Component::transform() const {
    return object_->transform();
}

World& Component::world() const {
    return object_->world();
}

std::string_view Component::typeName() const {
    return type_ ? std::string_view(type_->name) : "Unknown";
}

void Component::setEnabled(bool enabled) {
    if (enabled_ != enabled) {
        enabled_ = enabled;
        if (object_) {
            world().refreshRunning(*this);
        }
    }
}

bool Component::isDestroyed() const {
    return destroyed_ || object_->isDestroyed();
}

bool Component::isActive() const {
    return enabled_ && object_->activeInHierarchy() && !isDestroyed() && (created_ || world().isEditMode());
}

void Component::destroy() {
    world().destroyComponent(*this);
}

}  // namespace mutt::corgi
