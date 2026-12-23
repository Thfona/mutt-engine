#pragma once

#include <optional>
#include <span>
#include <vector>

#include "mutt/shepherd/document.h"

// What the Scene view shows and what is under the pointer. See docs/specs/shepherd.md §4.1.

namespace mutt::shepherd {

enum class IconKind { Empty, Camera, Collider, Script };

// Stands for an active object that draws nothing.
struct SceneIcon {
    Id64 id;
    Vec2 position;
    IconKind kind = IconKind::Empty;
};

// Those in an area. Later ones are in front.
std::vector<SceneIcon> sceneIcons(const SceneObjects& scene, const Rect& area);

// The size of an icon is the same on the screen for every zoom, so it is given in world units here. Without it, icons
// are not considered.
struct PickOptions {
    std::optional<float> iconRadius{};
};
// From front to back, with icons in front of everything that is drawn.
std::vector<Id64> objectsAt(const SceneObjects& scene, Vec2 point, const PickOptions& options = {});
// Everything that touches the area.
std::vector<Id64> objectsIn(const SceneObjects& scene, const Rect& area, const PickOptions& options = {});
// The object to select when the same place is clicked again: the one behind the current one, and the first after the
// last. Empty if there is nothing.
Id64 nextUnder(std::span<const Id64> objects, Id64 current);

// The area that the objects and their descendants cover. An object that draws nothing counts with its position.
std::optional<Rect> boundsOf(const SceneObjects& scene, std::span<const Id64> ids);

}  // namespace mutt::shepherd
