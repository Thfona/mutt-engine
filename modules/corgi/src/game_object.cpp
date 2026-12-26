#include "mutt/corgi/game_object.h"

#include <algorithm>
#include <format>

#include "mutt/beagle/log.h"
#include "mutt/corgi/scene.h"
#include "mutt/corgi/world.h"

namespace mutt::corgi {

namespace {

int levelsOf(const GameObject& object) {
    int below = 0;
    for (const auto& child : object.children()) {
        below = std::max(below, levelsOf(*child));
    }
    return below + 1;
}

}  // namespace

GameObject::GameObject(World& world, Scene& scene, Handle<GameObject> handle, std::string name)
    : world_(&world), scene_(&scene), handle_(handle), fileId_(Id64::random()), name_(std::move(name)),
      events_(world, handle) {
    transform_.object_ = this;
    transform_.dirty_ = true;
}

GameObject::~GameObject() = default;

Result<void> GameObject::setPersistent(bool persistent) {
    if (persistent && parent_) {
        return Error(ErrorCode::InvalidArgument,
                     std::format("\"{}\" is inside another object. Only objects at the top level can be persistent",
                                 name_));
    }
    if (persistent && !persistent_) {
        origin_ = scene_->path();
    }
    persistent_ = persistent;
    return {};
}

bool GameObject::runsWhilePaused() const {
    for (const GameObject* object = this; object; object = object->parent_) {
        if (object->runWhilePaused_) {
            return true;
        }
    }
    return false;
}

void GameObject::updateActiveInHierarchy() {
    activeInHierarchy_ = active_ && (!parent_ || parent_->activeInHierarchy_);
    for (const auto& child : children_) {
        child->updateActiveInHierarchy();
    }
}

void GameObject::setActive(bool active) {
    if (active_ != active) {
        active_ = active;
        updateActiveInHierarchy();
        world_->refreshRunning(*this);
    }
}

GameObject* GameObject::findChild(std::string_view name) const {
    for (const auto& child : children_) {
        if (child->name_ == name) {
            return child.get();
        }
        if (GameObject* found = child->findChild(name)) {
            return found;
        }
    }
    return nullptr;
}

std::uint64_t GameObject::treeRevision() const {
    const GameObject* top = this;
    while (top->parent_) {
        top = top->parent_;
    }
    return top->treeRevision_;
}

bool GameObject::isDescendantOf(const GameObject& other) const {
    for (const GameObject* object = parent_; object; object = object->parent_) {
        if (object == &other) {
            return true;
        }
    }
    return false;
}

Result<void> checkDepth(const GameObject* parent, int levels) {
    for (; parent; parent = parent->parent()) {
        ++levels;
    }
    if (levels > maximumLevels) {
        return Error(ErrorCode::InvalidArgument,
                     std::format("objects cannot be inside each other more than {} levels deep", maximumLevels));
    }
    return {};
}

Result<void> GameObject::setParent(GameObject* parent, Keep keep, int index) {
    MUTT_ASSERT_MAIN_THREAD();
    if (parent == this || (parent && parent->isDescendantOf(*this))) {
        return Error(ErrorCode::InvalidArgument,
                     std::format("\"{}\" cannot be placed inside itself or one of its descendants", name_));
    }
    if (parent && parent->destroyed_) {
        return Error(ErrorCode::InvalidArgument, std::format("\"{}\" is being destroyed", parent->name_));
    }
    if (parent && parent != parent_) {
        MUTT_TRY(checkDepth(parent, levelsOf(*this)));
    }
    if (destroyed_) {
        // It would leave the tree that is about to be freed, and stay forever.
        return Error(ErrorCode::InvalidArgument, std::format("\"{}\" is being destroyed", name_));
    }
    const Affine2 world = transform_.worldMatrix();
    world_->structureChanged(*this);  // the tree that it leaves

    auto& from = parent_ ? parent_->children_ : scene_->roots_;
    auto& to = parent ? parent->children_ : scene_->roots_;
    if (parent && parent->scene_ != scene_) {
        forEachInTree(*this, [&](GameObject& object) { object.scene_ = parent->scene_; });
    }
    const auto it = std::ranges::find(from, this, &std::unique_ptr<GameObject>::get);
    std::unique_ptr<GameObject> self = std::move(*it);
    from.erase(it);
    const auto position = index < 0 || static_cast<std::size_t>(index) > to.size() ? to.size()
                                                                                    : static_cast<std::size_t>(index);
    to.insert(to.begin() + static_cast<std::ptrdiff_t>(position), std::move(self));

    const bool changed = parent_ != parent;
    parent_ = parent;
    if (parent && persistent_) {
        persistent_ = false;
        MUTT_LOG_WARN("corgi", "\"{}\" is no longer persistent, because it was placed inside \"{}\"", name_,
                      parent->name_);
    }
    world_->structureChanged(*this);
    if (!changed) {
        return {};  // only the order among its siblings
    }
    // The flag may already be set, which would leave children with an old matrix.
    transform_.dirty_ = false;
    transform_.markDirty();
    if (keep == Keep::World && !transform_.setWorldMatrix(world)) {
        MUTT_LOG_WARN("corgi",
                      "the world transform of \"{}\" could not be kept exactly, because its new parent has unequal X "
                      "and Y scale",
                      name_);
    }
    if (keep == Keep::Local) {
        // It jumps to another place, so it must not streak across the screen, and a body goes with it.
        ++transform_.teleportCount_;
        transform_.resetFixedPose();
    }
    updateActiveInHierarchy();
    world_->refreshRunning(*this);
    return {};
}

Result<void> GameObject::moveToScene(Scene& scene) {
    MUTT_ASSERT_MAIN_THREAD();
    if (parent_) {
        return Error(ErrorCode::InvalidArgument,
                     std::format("\"{}\" is inside another object. Only objects at the top level can be moved", name_));
    }
    if (destroyed_) {
        return Error(ErrorCode::InvalidArgument, std::format("\"{}\" is being destroyed", name_));
    }
    persistent_ = false;  // it belongs to a scene again
    if (&scene == scene_) {
        return {};
    }
    auto& from = scene_->roots_;
    const auto it = std::ranges::find(from, this, &std::unique_ptr<GameObject>::get);
    std::unique_ptr<GameObject> self = std::move(*it);
    from.erase(it);
    forEachInTree(*this, [&](GameObject& object) { object.scene_ = &scene; });
    scene.roots_.push_back(std::move(self));
    world_->structureChanged(*this);
    return {};
}

std::vector<Component*> GameObject::allComponents() const {
    std::vector<Component*> all;
    all.reserve(components_.size() + 1);
    all.push_back(&transform());
    for (const auto& component : components_) {
        all.push_back(component.get());
    }
    return all;
}

Component* GameObject::getComponent(const collie::TypeInfo& type) const {
    if (transform_.type_ && transform_.type_->isA(type)) {
        return &transform();
    }
    for (const auto& component : components_) {
        if (component->type_ && component->type_->isA(type) && !component->isDestroyed()) {
            return component.get();
        }
    }
    return nullptr;
}

std::vector<Component*> GameObject::addRequirements(std::span<const collie::Requirement> requirements) {
    std::vector<Component*> added;
    for (const collie::Requirement& requirement : requirements) {
        if (getComponent(*requirement.type)) {
            continue;
        }
        const std::vector<Component*> deeper = addRequirements(requirement.add->requirements);
        added.insert(added.end(), deeper.begin(), deeper.end());
        const auto component = createComponent(*requirement.add);
        MUTT_ASSERT_MSG(component.ok(), "the registry accepted a requirement that cannot be created");
        if (component) {
            added.push_back(*component);
        }
    }
    return added;
}

Result<Component*> GameObject::addComponent(const collie::TypeInfo& type) {
    if (type.kind == collie::TypeKind::Component && type.create) {
        addRequirements(type.requirements);
    }
    return createComponent(type);
}

Result<Component*> GameObject::createComponent(const collie::TypeInfo& type) {
    if (type.kind != collie::TypeKind::Component) {
        return Error(ErrorCode::InvalidArgument, type.name + " is not a component");
    }
    if (type.cppType == typeid(Transform)) {
        return Error(ErrorCode::InvalidArgument, "every object already has a Transform, and cannot have another");
    }
    if (type.abstract || !type.create) {
        return Error(ErrorCode::InvalidArgument, type.name + " cannot be added itself. Add one of its variants");
    }
    // Only classes derived from Component are registered as components.
    std::unique_ptr<Component> component(static_cast<Component*>(type.create().release()));
    Component* raw = component.get();
    attach(std::move(component), &type);
    return raw;
}

void GameObject::attach(std::unique_ptr<Component> component, std::type_index type) {
    const collie::TypeInfo* info = world_->registry().find(type);
    MUTT_ASSERT_MSG(info, "the component type is not registered");
    if (info) {
        addRequirements(info->requirements);
    }
    attach(std::move(component), info);
}

void GameObject::attach(std::unique_ptr<Component> component, const collie::TypeInfo* type) {
    MUTT_ASSERT_MAIN_THREAD();
    component->object_ = this;
    component->type_ = type;
    component->fileId_ = Id64::random();
    world_->registerComponent(*component);
    components_.push_back(std::move(component));
}

void GameObject::destroy() {
    world_->destroyObject(*this);
}

}  // namespace mutt::corgi
