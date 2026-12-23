#pragma once

#include "mutt/collie/serialize.h"
#include "mutt/corgi/scene.h"

namespace mutt::corgi {

// Turns the objects of a scene into the data of a scene file.
struct SceneWriter final : private collie::ReferenceWriter {
    explicit SceneWriter(const Scene& source) : scene(source) {}

    Result<std::string> write() const;
    Result<collie::Value> writeObject(const GameObject& object) const;
    // Only those that differ from their defaults, and those that the type does not know.
    Result<collie::Object> properties(const Component& component) const;

private:
    Result<void> writeTree(const GameObject& object, collie::Array& list) const;
    std::optional<collie::FileReference> object(collie::ObjectRef reference) const override;
    std::optional<collie::FileReference> component(collie::ComponentRef reference) const override;

    const Scene& scene;
};

}  // namespace mutt::corgi
