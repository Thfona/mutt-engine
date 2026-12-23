#pragma once

#include <string>
#include <unordered_map>

#include "mutt/collie/serialize.h"
#include "mutt/corgi/scene.h"

namespace mutt::corgi {

// Keeps a component whose type is not registered, so that saving the scene does not lose it.
class UnknownComponent final : public Component {
public:
    std::string name;
    collie::Object properties;

protected:
    Callbacks callbacks() const override { return Callbacks::None; }
};

// Builds the objects of a scene file in an empty scene.
struct SceneReader final : private collie::ReferenceReader {
    explicit SceneReader(Scene& target) : scene(target) {}

    Result<void> read(const collie::Object& file);

private:
    struct Entry;
    struct PendingComponent {
        Component* component;
        const collie::Object* properties;
    };

    Result<void> createObject(const Entry& entry, GameObject* parent);
    Result<void> createComponent(GameObject& object, const collie::Value& value);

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
