#pragma once

#include <span>
#include <string>
#include <unordered_map>

#include "mutt/collie/serialize.h"
#include "mutt/corgi/scene.h"
#include "mutt/corgi/scene_edit.h"

namespace mutt::corgi {

// Keeps a component whose type is not registered, so that saving the scene does not lose it.
class UnknownComponent final : public Component {
public:
    std::string name;
    collie::Object properties;

protected:
    Callbacks callbacks() const override { return Callbacks::None; }
};

// The object in a file that holds Component::ownProperties.
inline constexpr const char* ownPropertiesKey = "properties";

// Builds the objects of a scene file in an empty scene.
struct SceneReader final : private collie::ReferenceReader {
    explicit SceneReader(Scene& target) : scene(target) {}

    Result<void> read(const collie::Object& file);
    // Changes objects of a scene that is being edited.
    Result<void> apply(std::span<const ObjectChange> changes);

private:
    struct Entry {
        const collie::Object* object = nullptr;
        Id64 id;
        std::string name = "GameObject";
        std::vector<std::size_t> children;
        std::optional<std::size_t> parent;
    };
    struct PendingComponent {
        Component* component;
        const collie::Object* properties;
    };

    Result<void> createObject(const Entry& entry, GameObject* parent);
    Result<void> createComponent(GameObject& object, const collie::Value& value);
    Result<void> changeObject(GameObject& object, const collie::Object& data);
    Result<void> changeProperties(Component& component, const collie::Object& values);
    // The values are those of the whole component. Never fails, because a script can change after a scene was saved.
    void setOwnProperties(Component& component, const collie::Object& values);

    Result<collie::Var> object(const collie::FileReference& reference) override;
    Result<collie::Var> component(const collie::FileReference& reference) override;
    Result<collie::Var> asset(const collie::AssetReference& reference, const std::string& assetType) override;

    Scene& scene;
    std::unordered_map<Id64, GameObject*> objects;
    std::unordered_map<Id64, Component*> components;
    std::vector<PendingComponent> pending;
    std::string requester;
};

}  // namespace mutt::corgi
