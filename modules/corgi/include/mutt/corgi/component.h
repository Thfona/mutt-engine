#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string_view>

#include "mutt/basenji/handle.h"
#include "mutt/basenji/id.h"
#include "mutt/collie/registry.h"

// See docs/specs/corgi.md §1 and §3.

namespace mutt::corgi {

class GameObject;
class Transform;
class World;

// Which callbacks a component wants, so that unused ones cost nothing.
enum class Callbacks : std::uint32_t {
    None = 0,
    Create = 1 << 0,
    Enable = 1 << 1,
    Start = 1 << 2,
    FixedUpdate = 1 << 3,
    Update = 1 << 4,
    Disable = 1 << 5,
    Destroy = 1 << 6,
    All = (1 << 7) - 1,
};
constexpr Callbacks operator|(Callbacks a, Callbacks b) {
    return static_cast<Callbacks>(static_cast<std::uint32_t>(a) | static_cast<std::uint32_t>(b));
}
constexpr bool has(Callbacks set, Callbacks callback) {
    return (static_cast<std::uint32_t>(set) & static_cast<std::uint32_t>(callback)) != 0;
}

class Component : public collie::Reflected {
public:
    Component() = default;
    ~Component() override;
    Component(const Component&) = delete;
    Component& operator=(const Component&) = delete;

    GameObject& gameObject() const { return *object_; }
    Transform& transform() const;
    World& world() const;
    Handle<Component> handle() const { return handle_; }
    // The registered type. nullptr for a component whose type is unknown.
    const collie::TypeInfo* type() const { return type_; }
    std::string_view typeName() const;
    // What must be on the same object. By default, what the type declares.
    virtual std::span<const collie::Requirement> requirements() const;
    // Properties of this component alone, such as those that a script declares. nullptr if it cannot have any. They can
    // change with the other properties. Files keep them in an object called "properties" beside the others.
    virtual const collie::TypeInfo* ownProperties() const { return nullptr; }
    // Values in the file that match none of them. They are kept when the scene is saved.
    const collie::Object& unusedProperties() const { return unusedProperties_; }
    void removeUnusedProperty(std::string_view name) { unusedProperties_.erase(name); }
    // Why the component cannot work, for the editor. Empty if all is well.
    virtual std::string problem() const { return {}; }
    Id64 fileId() const { return fileId_; }
    // Higher for components created later. Used to keep the order of equal elements stable.
    std::uint64_t creationIndex() const { return creationIndex_; }

    // The component's own setting.
    bool enabled() const { return enabled_; }
    // Runs OnEnable or OnDisable immediately if needed.
    void setEnabled(bool enabled);
    // Whether it runs: it is enabled, its object is active, and it is not being destroyed. In play mode, OnCreate must
    // have run as well.
    bool isActive() const;
    // It stays valid without receiving updates until step 6 of the frame. Refused for a Transform, and for a component
    // that another one on the object needs.
    Result<void> destroy();
    bool isDestroyed() const;
    // Expires after OnDestroy, and also when a script starts again with a new version of its file. For services that do
    // something for a component until then.
    std::weak_ptr<const void> lifetime() const;

protected:
    friend class GameObject;
    friend class Scene;
    friend class World;
    friend struct PrefabEdits;
    friend struct SceneReader;
    friend struct SceneWriter;

    // Read when the component is created.
    virtual Callbacks callbacks() const { return Callbacks::All; }
    // Lower runs first. The default comes from the type's registration.
    virtual int executionOrder() const { return type_ ? type_->executionOrder : 0; }

    // Called by the world only.
    virtual void OnCreate() {}
    virtual void OnEnable() {}
    virtual void OnStart() {}
    virtual void OnFixedUpdate(float) {}
    virtual void OnUpdate(float) {}
    virtual void OnDisable() {}
    virtual void OnDestroy() {}

private:
    GameObject* object_ = nullptr;
    const collie::TypeInfo* type_ = nullptr;
    Handle<Component> handle_;
    Id64 fileId_;
    Id64 prefabId_;  // in the file of the prefab, for a component that came from one. Edit mode only
    std::uint64_t creationIndex_ = 0;
    int order_ = 0;
    Callbacks callbacks_ = Callbacks::None;
    bool enabled_ = true;
    bool created_ = false;    // OnCreate has run
    bool running_ = false;    // OnEnable has run, and OnDisable has not
    bool started_ = false;    // OnStart has run
    bool destroyed_ = false;  // waits for step 6
    bool removed_ = false;    // about to be freed
    mutable std::shared_ptr<const void> lifetime_;  // made when first needed
    collie::Object unknownProperties_;
    collie::Object unusedProperties_;
};

}  // namespace mutt::corgi

namespace mutt::collie {

template <>
struct TypeTraits<Handle<corgi::GameObject>> {
    static PropertyType describe(const TypeRegistry&) { return {.kind = Kind::Object}; }
    static Var toVar(const TypeRegistry&, Handle<corgi::GameObject> value) {
        return value ? Var(ObjectRef{value.index, value.generation}) : Var();
    }
    static Result<Handle<corgi::GameObject>> fromVar(const TypeRegistry&, const Var& var) {
        if (var.isNull()) {
            return Handle<corgi::GameObject>{};
        }
        const ObjectRef* value = var.get<ObjectRef>();
        return value ? Result<Handle<corgi::GameObject>>(Handle<corgi::GameObject>{value->index, value->generation})
                     : wrongType("a GameObject", var);
    }
};

template <>
struct TypeTraits<Handle<corgi::Component>> {
    static PropertyType describe(const TypeRegistry&) { return {.kind = Kind::Component}; }
    static Var toVar(const TypeRegistry&, Handle<corgi::Component> value) {
        return value ? Var(ComponentRef{value.index, value.generation}) : Var();
    }
    static Result<Handle<corgi::Component>> fromVar(const TypeRegistry&, const Var& var) {
        if (var.isNull()) {
            return Handle<corgi::Component>{};
        }
        const ComponentRef* value = var.get<ComponentRef>();
        return value ? Result<Handle<corgi::Component>>(Handle<corgi::Component>{value->index, value->generation})
                     : wrongType("a component", var);
    }
};

}  // namespace mutt::collie
