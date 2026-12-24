#pragma once

#include <unordered_map>
#include <vector>

#include "mutt/collie/serialize.h"
#include "mutt/corgi/scene.h"

namespace mutt::corgi {

// Turns the objects of a scene into the data of a scene file.
struct SceneWriter final : private collie::ReferenceWriter {
    enum class Form {
        File,   // instances of prefabs keep only their differences, and paths lead to what is inside them
        State,  // every object is complete, and has an ID of its own. For undo and the clipboard
    };
    explicit SceneWriter(const Scene& source, Form chosen = Form::File) : scene(source), form(chosen) {}

    Result<std::string> write() const;
    Result<collie::Object> file(const char* format = "mutt.scene") const;
    // The entry of a prefab instance.
    Result<collie::Object> instanceEntry(const GameObject& root) const;
    // The entries of an object and its descendants.
    Result<collie::Array> tree(const GameObject& root) const;
    // Without its parent.
    Result<collie::Object> writeObject(const GameObject& object) const;
    // Only those that differ from their defaults, and those that the type does not know.
    Result<collie::Object> properties(const Component& component) const;

    // The objects of an instance that came from its prefab and are still in their place, by their ID in the prefab.
    using Parts = std::unordered_map<Id64, const GameObject*>;
    const Parts& partsOf(const GameObject& root) const;
    // How files name what came from the prefab of an instance: the path to an object, and the ID of a component.
    std::vector<Id64> pathInPrefab(const GameObject& root, Id64 id) const;
    Id64 innerId(const GameObject& root, Id64 component) const;

    // Writes everything below this object as if it were not in an instance, except for instances further down.
    const GameObject* baked = nullptr;

private:
    // What a flat file says about its objects and components, by their IDs.
    struct Names {
        std::unordered_map<Id64, std::vector<Id64>> paths;
        std::unordered_map<Id64, Id64> components;
    };
    const Names& namesOf(const PrefabLink& link) const;
    // The nearest instance that the object is in, or is the root of.
    const GameObject* instanceOf(const GameObject& object) const;

    Result<void> writeTree(const GameObject& object, collie::Array& list) const;
    Result<void> writeInstance(const GameObject& root, collie::Array& list) const;
    Result<collie::Value> writeAdded(const GameObject& object) const;
    Result<collie::Value> writeComponent(const Component& component) const;
    // Whether the instance that this one is compared with still has it. References to what it lacks are empty in both.
    bool isKept(const GameObject& object, Id64 component) const;
    // Its ID in the prefab if it is a part of an instance, or its own.
    Id64 idOf(const Component& component) const;
    std::vector<Id64> pathTo(const GameObject& object) const;
    std::optional<collie::FileReference> object(collie::ObjectRef reference) const override;
    std::optional<collie::FileReference> component(collie::ComponentRef reference) const override;

    const Scene& scene;
    Form form;
    const Parts* compared = nullptr;
    mutable std::unordered_map<const GameObject*, Parts> parts;
    mutable std::unordered_map<const collie::Object*, Names> names;
};

}  // namespace mutt::corgi
