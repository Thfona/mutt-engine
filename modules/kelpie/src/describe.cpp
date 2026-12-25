#include "describe.h"

#include <algorithm>
#include <format>
#include <utility>

#include "mutt/collie/serialize.h"
#include "mutt/husky/script.h"
#include "mutt/kelpie/server.h"
#include "mutt/shepherd/inspection.h"

namespace mutt::kelpie {
namespace {

using collie::Array;
using collie::Kind;
using collie::Object;
using collie::Property;
using collie::PropertyType;
using collie::TypeInfo;
using collie::TypeKind;
using collie::Value;
using collie::Var;

// Of one value, such as the cells of a tilemap.
constexpr std::size_t maximumValue = 4'000;

// For references inside of other values, which files write as IDs.
class Names final : public collie::ReferenceWriter {
public:
    explicit Names(const corgi::World& world) : world_(world) {}
    std::optional<collie::FileReference> object(collie::ObjectRef reference) const override {
        const auto* object = world_.find(Handle<corgi::GameObject>{reference.index, reference.generation});
        return object ? std::optional(collie::FileReference{{object->fileId()}, std::nullopt}) : std::nullopt;
    }
    std::optional<collie::FileReference> component(collie::ComponentRef reference) const override {
        const auto* component = world_.find(Handle<corgi::Component>{reference.index, reference.generation});
        return component ? std::optional(collie::FileReference{{component->gameObject().fileId()}, component->fileId()})
                         : std::nullopt;
    }

private:
    const corgi::World& world_;
};

Object propertiesOf(const corgi::World& world, const corgi::Component& component, const TypeInfo& type, bool isRunning) {
    Object values;
    for (const Property& property : type.properties) {
        if (isRunning || shepherd::isPartOfScene(property)) {
            values.set(property.name,
                       describeValue(world, property.type, property.get(TypeInfo::pointer(component))));
        }
    }
    return values;
}

std::string signatureOf(const collie::Method& method) {
    std::string text = method.name + "(";
    // The engine fills in the last parameter of a method that waits.
    const std::size_t count = method.parameters.size() - (method.waits ? 1 : 0);
    for (std::size_t i = 0; i < count; ++i) {
        const collie::Parameter& parameter = method.parameters[i];
        text += std::format("{}{}: {}{}", i > 0 ? ", " : "", parameter.name, parameter.type.name(),
                            parameter.type.optional ? " or nil" : "");
    }
    text += ")";
    for (std::size_t i = 0; i < method.results.size(); ++i) {
        text += (i > 0 ? ", " : " -> ") + method.results[i].name() + (method.results[i].optional ? " or nil" : "");
    }
    return text;
}

Object describeProperty(const Property& property) {
    Object entry;
    entry.set("name", property.name);
    entry.set("type", property.type.name());
    if (!property.defaultValue.isNull()) {
        if (auto value = collie::toValue(property.type, property.defaultValue, nullptr); value && !value->isNull()) {
            entry.set("default", std::move(value).value());
        }
    }
    if (property.min) {
        entry.set("min", *property.min);
    }
    if (property.max) {
        entry.set("max", *property.max);
    }
    const PropertyType& inner = property.type.kind == Kind::Array ? *property.type.element : property.type;
    if (inner.kind == Kind::Enum && inner.type) {
        Array choices;
        for (const auto& choice : inner.type->enumerators) {
            choices.emplace_back(choice.first);
        }
        entry.set("choices", std::move(choices));
    }
    if (!property.tooltip.empty()) {
        entry.set("about", property.tooltip);
    }
    if (property.readOnly) {
        entry.set("readOnly", true);
    } else if (property.transient) {
        entry.set("onlyWhilePlaying", true);
    }
    return entry;
}

// Events do not say who sends them, except in their descriptions.
bool mentions(const TypeInfo& event, const std::string& name) {
    return shepherd::matchesSearch(event.description, name) ||
           std::ranges::any_of(event.properties, [&](const Property& property) {
               return shepherd::matchesSearch(property.tooltip, name);
           });
}

}  // namespace

Value describeValue(const corgi::World& world, const PropertyType& type, const Var& value) {
    if (const auto* object = value.get<collie::ObjectRef>()) {
        const auto* found = world.find(Handle<corgi::GameObject>{object->index, object->generation});
        if (!found) {
            return {};
        }
        Object entry;
        entry.set("object", found->fileId().toString());
        entry.set("name", found->name());
        return entry;
    }
    if (const auto* component = value.get<collie::ComponentRef>()) {
        const auto* found = world.find(Handle<corgi::Component>{component->index, component->generation});
        if (!found) {
            return {};
        }
        Object entry;
        entry.set("object", found->gameObject().fileId().toString());
        entry.set("name", found->gameObject().name());
        entry.set("component", found->typeName());
        return entry;
    }
    if (const auto* asset = value.get<collie::AssetPointer>()) {
        return *asset ? Value((*asset)->path()) : Value();
    }
    if (const auto* list = value.get<collie::VarList>(); list && type.kind == Kind::Array) {
        Array items;
        for (const Var& item : *list) {
            items.push_back(describeValue(world, *type.element, item));
        }
        return items;
    }
    const Names names(world);
    auto written = collie::toValue(type, value, &names);
    if (!written) {
        return Value(std::format("(not shown: {})", written.error().text()));
    }
    if (written->asObject() || written->asArray()) {
        const auto text = writeLine(*written);
        if (!text || text->size() > maximumValue) {
            return Value(std::format("(not shown: {} characters)", text ? text->size() : 0));
        }
    }
    return std::move(written).value();
}

std::string titleOf(const corgi::Component& component) {
    const auto* script = dynamic_cast<const husky::Script*>(&component);
    return script && script->script().slot() ? std::format("Script {}", script->script().slot()->path())
                                             : std::string(component.typeName());
}

Array describeComponents(const corgi::GameObject& object, bool isRunning) {
    Array components;
    for (const corgi::Component* component : object.allComponents()) {
        Object entry;
        entry.set("type", component->typeName());
        if (component != &object.transform()) {
            entry.set("id", component->fileId().toString());
            if (!component->enabled()) {
                entry.set("enabled", false);
            }
        }
        if (const TypeInfo* type = component->type()) {
            entry.set("properties", propertiesOf(object.world(), *component, *type, isRunning));
        }
        if (const TypeInfo* own = component->ownProperties()) {
            entry.set("scriptProperties", propertiesOf(object.world(), *component, *own, isRunning));
        }
        components.emplace_back(std::move(entry));
    }
    return components;
}

Object describeType(const collie::TypeRegistry& registry, const TypeInfo& type) {
    Object result;
    result.set("name", type.name);
    result.set("about", type.description);
    if (type.base) {
        result.set("base", type.base->name);
    }
    if (!type.requirements.empty()) {
        Array required;
        for (const collie::Requirement& requirement : type.requirements) {
            required.emplace_back(requirement.type ? requirement.type->name : "");
        }
        result.set("requires", std::move(required));
    }
    Array properties;
    for (const Property& property : type.properties) {
        properties.emplace_back(describeProperty(property));
    }
    result.set("properties", std::move(properties));
    if (!type.enumerators.empty()) {
        Array values;
        for (const auto& value : type.enumerators) {
            values.emplace_back(value.first);
        }
        result.set("values", std::move(values));
    }
    Array methods;
    for (const collie::Method& method : type.methods) {
        Object entry;
        entry.set("call", signatureOf(method));
        entry.set("about", method.description);
        if (method.waits) {
            entry.set("waits", true);
        }
        methods.emplace_back(std::move(entry));
    }
    result.set("methods", std::move(methods));
    if (type.kind == TypeKind::Component) {
        Array events;
        for (const auto& event : registry.types()) {
            if (event->kind != TypeKind::Event) {
                continue;
            }
            for (const TypeInfo* part = &type; part; part = part->base) {
                if (part->name != "Component" && mentions(*event, part->name)) {
                    Object entry;
                    entry.set("name", event->name);
                    entry.set("about", event->description);
                    events.emplace_back(std::move(entry));
                    break;
                }
            }
        }
        result.set("events", std::move(events));
    }
    return result;
}

}  // namespace mutt::kelpie
