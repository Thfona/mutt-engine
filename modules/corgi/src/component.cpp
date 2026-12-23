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

std::span<const collie::Requirement> Component::requirements() const {
    return type_ ? std::span<const collie::Requirement>(type_->requirements) : std::span<const collie::Requirement>();
}

void Component::setEnabled(bool enabled) {
    if (enabled_ != enabled) {
        enabled_ = enabled;
        if (object_) {
            world().refreshRunning(*this);
        }
    }
}

std::weak_ptr<const void> Component::lifetime() const {
    if (!lifetime_ && !removed_) {
        lifetime_ = std::make_shared<char>();
    }
    return lifetime_;
}

bool Component::isDestroyed() const {
    return destroyed_ || object_->isDestroyed();
}

bool Component::isActive() const {
    return enabled_ && object_->activeInHierarchy() && !isDestroyed() && (created_ || world().isEditMode());
}

Result<void> Component::destroy() {
    return world().destroyComponent(*this);
}

}  // namespace mutt::corgi
