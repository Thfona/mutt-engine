#pragma once

#include <deque>
#include <span>
#include <string>
#include <unordered_map>

#include "mutt/collie/serialize.h"
#include "mutt/corgi/scene.h"
#include "mutt/corgi/scene_edit.h"
#include "mutt/corgi/world.h"
#include "prefab_file.h"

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
    // Adds an instance of a prefab to a scene that may be live.
    Result<GameObject*> instantiate(const labrador::AssetRef<PrefabAsset>& prefab, const InstanceOptions& options);
    // The same without any differences, to compare others with it.
    Result<void> buildPlain(const PrefabLink& link, Id64 instance);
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

    // Checks an entry and adds it to the others.
    Result<void> addEntry(const collie::Object& object, std::size_t number);
    // Adds the entries of a prefab instance.
    Result<void> addInstance(const collie::Object& object, std::size_t number);
    Result<Id64> readParent(const Entry& entry) const;
    // Creates all entries. Those without a parent get this one.
    Result<void> build(GameObject* outer);
    Result<void> readProperties();
    // Where an object or component came from, which only edit mode remembers.
    void setLink(GameObject& object, const collie::Object& data);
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
    std::deque<collie::Object> expanded;  // the objects of prefab instances
    std::vector<Entry> entries;
    std::unordered_map<Id64, std::size_t> indices;
    std::shared_ptr<const collie::Object> plainFile;  // that all links refer to, in place of the current version
    std::unordered_map<Id64, GameObject*> objects;
    std::unordered_map<Id64, Component*> components;
    std::vector<PendingComponent> pending;
    std::string requester;
};

}  // namespace mutt::corgi
