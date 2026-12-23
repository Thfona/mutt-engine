#pragma once

#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "mutt/collie/registry.h"
#include "mutt/shepherd/command.h"

// What the Inspector shows and changes for one or several objects, without its appearance. It is built from Collie's
// metadata only. See docs/specs/shepherd.md §4.4.

namespace mutt::shepherd {

// The same component on each of the selected objects.
struct ComponentGroup {
    struct Target {
        Id64 object;
        Id64 component;
    };
    std::string name;                        // of the type
    const collie::TypeInfo* type = nullptr;  // nullptr if the type is unknown
    // The properties that the script of a component declares. nullptr for components without a script.
    const collie::TypeInfo* own = nullptr;
    std::string title;  // what the Inspector calls it, such as "Sprite Renderer", or the name of the script file
    bool isTransform = false;
    std::vector<Target> targets;
};

// The components that all of the objects have, in the order of the last one. If objects have several of a type, the
// first ones belong together, then the second ones, and so on. Script components belong together if they use the same
// script.
std::vector<ComponentGroup> commonComponents(const SceneObjects& scene, std::span<const Id64> objects);

// --- Values of a property, one for each target ---

// Whether it can be changed in a scene. Others, such as the velocity of a body, only have a meaning while playing.
bool isPartOfScene(const collie::Property& property);

std::vector<collie::Var> propertyValues(const SceneObjects& scene, const ComponentGroup& group,
                                        const collie::Property& property);
std::vector<bool> enabledValues(const SceneObjects& scene, const ComponentGroup& group);
bool allEqual(std::span<const collie::Var> values);

using Change = std::function<collie::Var(const collie::Var& old)>;
// Changes the value of every target. A part of a value, such as the x of a position, can change while the rest stays
// different for each object.
void changeProperty(CommandScope& edit, const SceneObjects& scene, const ComponentGroup& group,
                    const collie::Property& property, const Change& change);
void resetProperty(CommandScope& edit, const ComponentGroup& group, const collie::Property& property);
// Names of saved values that match no property of the first target, because its script has changed.
std::vector<std::string> unusedProperties(const SceneObjects& scene, const ComponentGroup& group);
void removeUnusedProperty(CommandScope& edit, const ComponentGroup& group, std::string_view name);
void setEnabled(CommandScope& edit, const ComponentGroup& group, bool enabled);
void removeComponents(CommandScope& edit, const ComponentGroup& group);

// A new item for a list, and the value that a struct or number starts with.
collie::Var initialValue(const collie::PropertyType& type);

// --- Choices ---

struct ComponentChoice {
    std::string name;
    std::string category;
    std::string description;
};
// Every component that can be added, sorted by category and name.
std::vector<ComponentChoice> componentChoices(const collie::TypeRegistry& registry);
// Whether a name matches what was typed into a search box. Upper and lower case are the same.
bool matchesSearch(std::string_view name, std::string_view search);

// The entries of a list that a property names with Attr::choices, such as "renderLayers". Empty if it is unknown.
std::vector<std::string> namedChoices(Engine& engine, std::string_view list);
// The entry that a value means, which has another name if a layer was renamed.
std::string currentChoice(Engine& engine, std::string_view list, const std::string& value);

struct ReferenceChoice {
    std::string label;
    collie::Var value;
};
// Everything in the scene that a property of this type can refer to.
std::vector<ReferenceChoice> referenceChoices(const SceneObjects& scene, const collie::PropertyType& type);
// The reference to an object that was dropped on a property. Empty if it has no matching component.
std::optional<collie::Var> referenceTo(const SceneObjects& scene, const collie::PropertyType& type, Id64 object);
// What a reference shows, such as "Hero" or "Hero (Rigidbody)". Empty for no reference.
std::string referenceLabel(const SceneObjects& scene, const collie::Var& value);

// Why an object has a warning icon: a component of an unknown type, a script with a mistake, or an asset that
// did not load. Empty if all is well.
std::string problemOf(const corgi::GameObject& object);

}  // namespace mutt::shepherd
