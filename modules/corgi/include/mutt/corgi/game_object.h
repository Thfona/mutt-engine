#pragma once

#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "mutt/corgi/component.h"
#include "mutt/corgi/events.h"
#include "mutt/corgi/prefab.h"
#include "mutt/corgi/transform.h"

namespace mutt::corgi {

class Scene;

// What stays the same when an object gets another parent.
enum class Keep { World, Local };

// An object in a scene. Behavior comes from components, so this class is final. Created with Scene::createObject.
class GameObject final : public collie::Reflected {
public:
    ~GameObject() override;

    Handle<GameObject> handle() const { return handle_; }
    Id64 fileId() const { return fileId_; }
    World& world() const { return *world_; }
    Scene& scene() const { return *scene_; }
    // Moves an object of the top level and its descendants to another scene, where it comes last. It is no longer
    // persistent, because it now belongs to that scene.
    Result<void> moveToScene(Scene& scene);

    const std::string& name() const { return name_; }
    void setName(std::string name) { name_ = std::move(name); }

    // The object's own setting. OnEnable and OnDisable run immediately.
    bool active() const { return active_; }
    void setActive(bool active);
    // Whether the object and all its ancestors are active.
    bool activeInHierarchy() const { return activeInHierarchy_; }

    // Keeps updating during a game pause, together with all descendants.
    bool runWhilePaused() const { return runWhilePaused_; }
    void setRunWhilePaused(bool run) { runWhilePaused_ = run; }
    bool runsWhilePaused() const;

    // Whether the object and its descendants are kept when the scene changes. Only for objects at the top level.
    bool persistent() const { return persistent_; }
    Result<void> setPersistent(bool persistent);

    // The link of the root of a prefab instance. nullptr for other objects, and always during play.
    const PrefabLink* prefab() const { return prefab_.get(); }

    Transform& transform() const { return const_cast<Transform&>(transform_); }
    GameObject* parent() const { return parent_; }
    // Changes whenever World::structureRevision does because of something in the same tree, up to the object without a
    // parent. No two trees have the same number.
    std::uint64_t treeRevision() const;
    std::span<const std::unique_ptr<GameObject>> children() const { return children_; }
    // The first match among all descendants, in tree order.
    GameObject* findChild(std::string_view name) const;
    bool isDescendantOf(const GameObject& other) const;
    // Refuses the object itself, its descendants, and objects of another scene. A parent of nullptr moves the object to
    // the top level. The index is the position among the new siblings, and -1 means last.
    Result<void> setParent(GameObject* parent, Keep keep = Keep::World, int index = -1);

    // The first match in the order in which components were added. Base types match as well. nullptr if there is none.
    template <class T>
    T* getComponent() const {
        if (T* match = dynamic_cast<T*>(static_cast<Component*>(&transform()))) {
            return match;
        }
        for (const auto& component : components_) {
            if (T* match = dynamic_cast<T*>(component.get()); match && !component->isDestroyed()) {
                return match;
            }
        }
        return nullptr;
    }
    template <class T>
    std::vector<T*> getComponents() const {
        std::vector<T*> matches;
        for (Component* component : allComponents()) {
            if (T* match = dynamic_cast<T*>(component); match && !component->isDestroyed()) {
                matches.push_back(match);
            }
        }
        return matches;
    }
    template <class T>
    bool hasComponent() const {
        return getComponent<T>() != nullptr;
    }
    Component* getComponent(const collie::TypeInfo& type) const;
    // The transform first, then the others in the order in which they were added.
    std::vector<Component*> allComponents() const;

    // Adds the components that it requires first. Asserts that the type is registered. During play, OnCreate runs in
    // step 6 of the frame.
    template <class T>
    T* addComponent() {
        auto component = std::make_unique<T>();
        T* raw = component.get();
        attach(std::move(component), typeid(T));
        return raw;
    }
    Result<Component*> addComponent(const collie::TypeInfo& type);
    // Adds what is missing, with default values, and returns it.
    std::vector<Component*> addRequirements(std::span<const collie::Requirement> requirements);

    // This object's own channel.
    EventChannel& events() { return events_; }

    // The object stays valid without receiving updates until step 6 of the frame. Children are destroyed as well.
    void destroy();
    bool isDestroyed() const { return destroyed_; }

private:
    friend class Component;
    friend class Scene;
    friend class World;
    friend struct PrefabEdits;
    friend struct SceneReader;
    friend struct SceneWriter;

    GameObject(World& world, Scene& scene, Handle<GameObject> handle, std::string name);
    void attach(std::unique_ptr<Component> component, std::type_index type);
    // Without adding requirements.
    void attach(std::unique_ptr<Component> component, const collie::TypeInfo* type);
    Result<Component*> createComponent(const collie::TypeInfo& type);
    // Recalculates activeInHierarchy for this object and its descendants, without running callbacks.
    void updateActiveInHierarchy();

    World* world_;
    Scene* scene_;
    Handle<GameObject> handle_;
    Id64 fileId_;
    std::string name_;
    bool active_ = true;
    bool activeInHierarchy_ = true;
    bool runWhilePaused_ = false;
    bool destroyed_ = false;
    bool persistent_ = false;
    std::string origin_;  // the scene that a persistent object was loaded from
    // In edit mode, for objects in a prefab instance.
    std::unique_ptr<PrefabLink> prefab_;
    Id64 prefabId_;      // in the file of the prefab
    Id64 prefabParent_;  // the ID of its parent there
    GameObject* parent_ = nullptr;
    std::uint64_t treeRevision_ = 0;  // only used while there is no parent
    Transform transform_;
    EventChannel events_;
    std::vector<std::unique_ptr<Component>> components_;
    std::vector<std::unique_ptr<GameObject>> children_;
};

// Calls the function for an object and all its descendants, parents first.
template <class Object, class Function>
void forEachInTree(Object& object, Function&& function) {
    function(object);
    for (const auto& child : object.children()) {
        forEachInTree(*child, function);
    }
}

// How deep objects can be inside each other. Functions that visit a tree call themselves for each level, so without a
// limit, a very long chain of objects would overflow the stack.
constexpr int maximumLevels = 1000;

// Whether something with this many levels fits into the parent, or nullptr for the top level.
Result<void> checkDepth(const GameObject* parent, int levels = 1);

}  // namespace mutt::corgi
