#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "mutt/shepherd/command.h"

// Commands of the Hierarchy and Scene view that concern whole objects. Each is one undo step.
// See docs/specs/shepherd.md §4.3 and §6.

namespace mutt::shepherd {

// Adds an object with these components, last under its parent, at a position in the world. While a prefab is open, its
// root takes the place of the top level.
Result<Id64> createObject(Document& document, std::string name, Id64 parent = {}, Vec2 position = {},
                          std::span<const std::string_view> components = {});
// Makes an object for each asset that can be shown in a scene, called like its file: a sprite for an image, an animated
// sprite for a clip, and a tilemap for a tileset. A prefab becomes an instance. Others are skipped. Returns nothing if
// there is none. The position is in the world.
bool canBePlaced(const Document& document, const std::string& path);
Result<std::vector<Id64>> placeAssets(Document& document, std::span<const std::string> paths, Vec2 position,
                                      Id64 parent = {});
// Objects that do not exist are skipped.
Result<void> deleteObjects(Document& document, std::span<const Id64> ids);
// Moves objects under a parent, or to the top level, in front of the child that is at the index now. -1 is the last
// place. They keep their order.
Result<void> moveObjects(Document& document, std::span<const Id64> ids, Id64 parent, int index = -1,
                         corgi::Keep keep = corgi::Keep::World);

// Moves each object straight down until it rests on something solid. Returns the names of those that stay where they are,
// because there is nothing below them. See docs/specs/shepherd.md §9.7.
Result<std::vector<std::string>> dropToGround(Document& document, std::span<const Id64> ids);

// --- Clipboard ---

// The objects with their descendants as text, in the format mutt.clipboard.
Result<std::string> copyObjects(const Document& document, std::span<const Id64> ids);
// Whether pasting could work.
bool isClipboardText(std::string_view text);
// Puts copies beside the originals, or last under the same parent if the originals are gone. Returns the topmost copies.
// Everything gets a new ID, and references within the group point to the copies. Other references are kept if their
// target is in the scene.
Result<std::vector<Id64>> pasteObjects(Document& document, std::string_view text, std::string name = "Paste");
Result<std::vector<Id64>> duplicateObjects(Document& document, std::span<const Id64> ids);

}  // namespace mutt::shepherd
