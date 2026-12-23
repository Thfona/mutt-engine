#include "mutt/shepherd/inspection.h"

#include <algorithm>
#include <cctype>
#include <format>
#include <map>

#include "mutt/boxer/physics_service.h"
#include "mutt/collie/serialize.h"
#include "mutt/dalmatian/rendering_service.h"
#include "mutt/labrador/asset.h"

namespace mutt::shepherd {
namespace {

using collie::Kind;
using collie::Var;
using corgi::Component;
using corgi::GameObject;

// Names of unknown types are only in their data.
std::vector<std::string> unknownNames(const GameObject& object) {
    std::vector<std::string> names;
    const auto data = corgi::writeObject(object);
    const collie::Value* list = data ? data->find("components") : nullptr;
    if (list && list->asArray()) {
        for (const collie::Value& item : *list->asArray()) {
            const collie::Value* type = item.asObject() ? item.asObject()->find("type") : nullptr;
            names.push_back(type && type->asString() ? *type->asString() : std::string());
        }
    }
    return names;
}

struct Found {
    std::string name;
    Component* component;
    int number;  // counts the components of this type on the object
};

std::vector<Found> componentsOf(const GameObject& object) {
    std::vector<Found> result;
    std::map<std::string, int> counts;
    std::vector<std::string> names;
    const std::vector<Component*> components = object.allComponents();
    for (std::size_t i = 0; i < components.size(); ++i) {
        std::string name;
        if (components[i]->type()) {
            name = components[i]->type()->name;
        } else {
            if (names.empty()) {
                names = unknownNames(object);
            }
            // The first component is the Transform, which the data keeps apart.
            name = i > 0 && i - 1 < names.size() ? names[i - 1] : "Unknown";
        }
        const int number = counts[name]++;
        result.push_back({std::move(name), components[i], number});
    }
    return result;
}

Component* find(const Document& document, const ComponentGroup::Target& target) {
    const GameObject* object = document.find(target.object);
    if (!object) {
        return nullptr;
    }
    for (Component* component : object->allComponents()) {
        if (component->fileId() == target.component) {
            return component;
        }
    }
    return nullptr;
}

bool hasBrokenAsset(const Var& value, std::string& path) {
    if (const auto* asset = value.get<collie::AssetPointer>()) {
        const auto slot = std::dynamic_pointer_cast<labrador::AssetSlot>(*asset);
        if (slot && !slot->isLoaded()) {
            path = slot->path();
            return true;
        }
    } else if (const auto* list = value.get<collie::VarList>()) {
        return std::ranges::any_of(*list, [&](const Var& item) { return hasBrokenAsset(item, path); });
    } else if (const auto* fields = value.get<collie::VarStruct>()) {
        return std::ranges::any_of(fields->fields, [&](const auto& item) { return hasBrokenAsset(item.second, path); });
    }
    return false;
}

Var toVar(const GameObject& object) { return collie::ObjectRef{object.handle().index, object.handle().generation}; }
Var toVar(const Component& component) {
    return collie::ComponentRef{component.handle().index, component.handle().generation};
}

bool matches(const Component& component, const collie::PropertyType& type) {
    return component.type() && (!type.type || component.type()->isA(*type.type));
}

}  // namespace

std::vector<ComponentGroup> commonComponents(const Document& document, std::span<const Id64> objects) {
    std::vector<ComponentGroup> groups;
    if (objects.empty() || !document.find(objects.back())) {
        return groups;
    }
    std::vector<std::vector<Found>> others;
    for (const Id64 id : objects.first(objects.size() - 1)) {
        if (const GameObject* object = document.find(id)) {
            others.push_back(componentsOf(*object));
        }
    }
    const GameObject& last = *document.find(objects.back());
    for (const Found& found : componentsOf(last)) {
        ComponentGroup group{found.name, found.component->type(), found.component == &last.transform(), {}};
        for (const auto& list : others) {
            const auto it = std::ranges::find_if(list, [&](const Found& other) {
                return other.number == found.number && other.name == found.name;
            });
            if (it != list.end()) {
                group.targets.push_back({it->component->gameObject().fileId(), it->component->fileId()});
            }
        }
        if (group.targets.size() == others.size()) {
            group.targets.push_back({last.fileId(), found.component->fileId()});
            groups.push_back(std::move(group));
        }
    }
    return groups;
}

bool isPartOfScene(const collie::Property& property) { return !property.readOnly && !property.transient; }

std::vector<Var> propertyValues(const Document& document, const ComponentGroup& group,
                                const collie::Property& property) {
    std::vector<Var> values;
    for (const auto& target : group.targets) {
        if (const Component* component = find(document, target)) {
            values.push_back(property.get(collie::TypeInfo::pointer(*component)));
        }
    }
    return values;
}

std::vector<bool> enabledValues(const Document& document, const ComponentGroup& group) {
    std::vector<bool> values;
    for (const auto& target : group.targets) {
        if (const Component* component = find(document, target)) {
            values.push_back(component->enabled());
        }
    }
    return values;
}

bool allEqual(std::span<const Var> values) {
    return std::ranges::all_of(values, [&](const Var& value) { return value == values.front(); });
}

void changeProperty(CommandScope& edit, const Document& document, const ComponentGroup& group,
                    const collie::Property& property, const Change& change) {
    for (const auto& target : group.targets) {
        if (const Component* component = find(document, target)) {
            edit.object(target.object)
                .set(target.component, property.name, change(property.get(collie::TypeInfo::pointer(*component))));
        }
    }
}

void resetProperty(CommandScope& edit, const ComponentGroup& group, const collie::Property& property) {
    for (const auto& target : group.targets) {
        edit.object(target.object).reset(target.component, property.name);
    }
}

void setEnabled(CommandScope& edit, const ComponentGroup& group, bool enabled) {
    for (const auto& target : group.targets) {
        edit.object(target.object).set(target.component, "enabled", enabled);
    }
}

void removeComponents(CommandScope& edit, const ComponentGroup& group) {
    for (const auto& target : group.targets) {
        edit.object(target.object).removeComponent(target.component);
    }
}

Var initialValue(const collie::PropertyType& type) {
    if (type.optional) {
        return {};
    }
    switch (type.kind) {
        case Kind::Bool: return false;
        case Kind::Int32:
        case Kind::Int64: return std::int64_t{0};
        case Kind::Float:
        case Kind::Double: return 0.0;
        case Kind::String: return std::string();
        case Kind::Vec2: return Vec2{};
        case Kind::Rect: return Rect{};
        case Kind::Color: return Color::white();
        case Kind::Enum:
            return type.type && !type.type->enumerators.empty() ? Var(type.type->enumerators.front().first) : Var();
        case Kind::Struct: {
            collie::VarStruct fields;
            if (type.type) {
                for (const collie::Property& property : type.type->properties) {
                    if (!property.readOnly) {
                        fields.fields.emplace_back(property.name, property.defaultValue);
                    }
                }
            }
            return fields;
        }
        case Kind::Array: return collie::VarList();
        default: return {};
    }
}

std::vector<ComponentChoice> componentChoices(const collie::TypeRegistry& registry) {
    std::vector<ComponentChoice> choices;
    for (const auto& type : registry.types()) {
        if (type->kind == collie::TypeKind::Component && type->create && type->name != "Transform") {
            choices.push_back({type->name, type->category.empty() ? "Other" : type->category, type->description});
        }
    }
    std::ranges::sort(choices, {}, [](const ComponentChoice& choice) {
        return std::tie(choice.category, choice.name);
    });
    return choices;
}

bool matchesSearch(std::string_view name, std::string_view search) {
    const auto same = [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
    };
    return !std::ranges::search(name, search, same).empty() || search.empty();
}

std::vector<std::string> namedChoices(Engine& engine, std::string_view list) {
    if (list == "renderLayers") {
        const auto settings = collie::readStruct<dalmatian::RenderingSettings>(
            engine.registry(), engine.project().section("rendering"), "rendering");
        return settings ? settings->layers : std::vector<std::string>();
    }
    if (list == "collisionLayers") {
        const auto settings = collie::readStruct<boxer::PhysicsSettings>(engine.registry(),
                                                                         engine.project().section("physics"), "physics");
        return settings ? settings->layers : std::vector<std::string>();
    }
    return {};
}

std::vector<ReferenceChoice> referenceChoices(const Document& document, const collie::PropertyType& type) {
    std::vector<ReferenceChoice> choices;
    for (const auto& root : document.scene().roots()) {
        forEachInTree(*root, [&](const GameObject& object) {
            if (type.kind == Kind::Object) {
                choices.push_back({object.name(), toVar(object)});
                return;
            }
            for (const Component* component : object.allComponents()) {
                if (matches(*component, type)) {
                    choices.push_back({std::format("{} ({})", object.name(), component->typeName()), toVar(*component)});
                }
            }
        });
    }
    return choices;
}

std::optional<Var> referenceTo(const Document& document, const collie::PropertyType& type, Id64 id) {
    const GameObject* object = document.find(id);
    if (!object) {
        return std::nullopt;
    }
    if (type.kind == Kind::Object) {
        return toVar(*object);
    }
    if (type.kind == Kind::Component) {
        // Any component fits an open type, but the Transform is rarely the one that is meant.
        std::vector<Component*> components = object->allComponents();
        std::ranges::rotate(components, components.begin() + 1);
        for (const Component* component : components) {
            if (matches(*component, type)) {
                return toVar(*component);
            }
        }
    }
    return std::nullopt;
}

std::string referenceLabel(const Document& document, const Var& value) {
    if (const auto* reference = value.get<collie::ObjectRef>()) {
        const auto* object = document.world().find(Handle<GameObject>{reference->index, reference->generation});
        return object ? object->name() : "Missing";
    }
    if (const auto* reference = value.get<collie::ComponentRef>()) {
        const auto* component = document.world().find(Handle<Component>{reference->index, reference->generation});
        return component ? std::format("{} ({})", component->gameObject().name(), component->typeName()) : "Missing";
    }
    return {};
}

std::string problemOf(const GameObject& object) {
    for (const Component* component : object.allComponents()) {
        if (!component->type()) {
            return "It has a component of a type that this editor does not know. It is kept in the file.";
        }
        for (const collie::Property& property : component->type()->properties) {
            const Kind kind = property.type.kind;
            if (kind != Kind::Asset && kind != Kind::Array && kind != Kind::Struct) {
                continue;
            }
            std::string path;
            if (hasBrokenAsset(property.get(collie::TypeInfo::pointer(*component)), path)) {
                return std::format("{} could not be loaded for {}.", path.empty() ? "An asset" : path,
                                   component->typeName());
            }
        }
    }
    return {};
}

}  // namespace mutt::shepherd
