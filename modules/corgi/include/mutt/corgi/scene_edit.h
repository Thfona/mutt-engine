#pragma once

#include <cstddef>
#include <optional>
#include <span>

#include "mutt/corgi/scene.h"

// Reads and restores single objects of a scene in edit mode, which is how the editor undoes changes.
// See docs/specs/shepherd.md §3.2.

namespace mutt::corgi {

struct ObjectState {
    Id64 parent{};          // empty at the top level
    std::size_t index = 0;  // among its siblings
    collie::Object data{};  // its entry in a scene file, without the parent

    friend bool operator==(const ObjectState&, const ObjectState&) = default;
};

struct ObjectChange {
    Id64 id{};
    std::optional<ObjectState> state{};  // empty if the object is deleted
};

// The entry of an object in a scene file, without its parent.
Result<collie::Object> writeObject(const GameObject& object);

// Creates, changes, moves, and deletes objects until each has the given state. Objects and components that exist already
// stay the same ones, and only properties that differ are set. The list must contain every object whose state differs,
// including the descendants of a deleted one. Objects that only move up or down because a sibling came or went may be
// left out.
Result<void> applyChanges(Scene& scene, std::span<const ObjectChange> changes);

// Empties every property that refers to an object or component that no longer exists.
void clearDeadReferences(Scene& scene);

}  // namespace mutt::corgi
