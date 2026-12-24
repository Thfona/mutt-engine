#include "mutt/corgi/scene_edit.h"

#include <algorithm>
#include <format>

#include "mutt/beagle/log.h"
#include "mutt/corgi/world.h"
#include "scene_reader.h"
#include "scene_writer.h"

namespace mutt::corgi {
namespace {

using collie::Object;
using collie::Value;

// Returns whether anything was emptied.
bool clearDead(collie::Var& var, const World& world) {
    if (const auto* object = var.get<collie::ObjectRef>()) {
        if (!world.find(Handle<GameObject>{object->index, object->generation})) {
            var = {};
            return true;
        }
    } else if (const auto* component = var.get<collie::ComponentRef>()) {
        if (!world.find(Handle<Component>{component->index, component->generation})) {
            var = {};
            return true;
        }
    } else if (auto* list = std::get_if<collie::VarList>(&var.data)) {
        bool changed = false;
        for (collie::Var& item : *list) {
            changed = clearDead(item, world) || changed;
        }
        return changed;
    } else if (auto* fields = std::get_if<collie::VarStruct>(&var.data)) {
        bool changed = false;
        for (auto& [name, item] : fields->fields) {
            changed = clearDead(item, world) || changed;
        }
        return changed;
    }
    return false;
}

const std::string* textOf(const Object& object, std::string_view key) {
    const Value* value = object.find(key);
    return value ? value->asString() : nullptr;
}

}  // namespace

Result<Object> writeObject(const GameObject& object) {
    return SceneWriter(object.scene(), SceneWriter::Form::State).writeObject(object);
}

Result<void> applyChanges(Scene& scene, std::span<const ObjectChange> changes) {
    MUTT_ASSERT_MAIN_THREAD();
    MUTT_ASSERT_MSG(scene.world().isEditMode(), "only a scene that is being edited can be restored");
    return SceneReader(scene).apply(changes);
}

void clearDeadReferences(Scene& scene) {
    for (const auto& root : scene.roots()) {
        forEachInTree(*root, [&](GameObject& object) {
            for (Component* component : object.allComponents()) {
                if (!component->type()) {
                    continue;
                }
                void* pointer = collie::TypeInfo::pointer(*component);
                std::vector<const collie::Property*> properties;
                for (const collie::TypeInfo* type : {component->type(), component->ownProperties()}) {
                    if (type) {
                        for (const collie::Property& property : type->properties) {
                            properties.push_back(&property);
                        }
                    }
                }
                for (const collie::Property* item : properties) {
                    const collie::Property& property = *item;
                    if (property.readOnly) {
                        continue;
                    }
                    collie::Var value = property.get(pointer);
                    if (clearDead(value, scene.world())) {
                        if (const auto result = property.set(pointer, std::move(value)); !result) {
                            MUTT_LOG_ERROR("corgi", "{}.{} of \"{}\" could not be emptied: {}", component->typeName(),
                                           property.name, object.name(), result.error().text());
                        }
                    }
                }
            }
        });
    }
}

Result<void> SceneReader::apply(std::span<const ObjectChange> changes) {
    World& world = scene.world();
    world.applyDestruction();
    for (const auto& root : scene.roots_) {
        forEachInTree(*root, [&](GameObject& object) {
            objects.emplace(object.fileId(), &object);
            for (const auto& component : object.components_) {
                components.emplace(component->fileId(), component.get());
            }
        });
    }

    // Every changed object first moves to the end of the top level. The others then have the order that they had, so the
    // changed ones reach their places if they are inserted from first to last. No object can end up inside itself.
    for (const ObjectChange& change : changes) {
        if (const auto it = objects.find(change.id); it != objects.end()) {
            MUTT_TRY(it->second->setParent(nullptr, Keep::Local));
        }
    }
    for (const ObjectChange& change : changes) {
        const auto it = objects.find(change.id);
        if (change.state || it == objects.end()) {
            continue;
        }
        GameObject* removed = it->second;
        forEachInTree(*removed, [&](GameObject& object) {
            objects.erase(object.fileId());
            for (const auto& component : object.components_) {
                components.erase(component->fileId());
            }
        });
        removed->destroy();
    }
    for (const ObjectChange& change : changes) {
        if (!change.state) {
            continue;
        }
        const std::string* name = textOf(change.state->data, "name");
        Entry entry;
        entry.object = &change.state->data;
        entry.id = change.id;
        entry.name = name ? *name : entry.name;
        const auto it = objects.find(change.id);
        auto result = it != objects.end() ? changeObject(*it->second, change.state->data) : createObject(entry, nullptr);
        if (!result) {
            return std::move(result).error().withContext(std::format("object \"{}\"", entry.name));
        }
    }
    world.applyDestruction();

    std::vector<const ObjectChange*> moves;
    for (const ObjectChange& change : changes) {
        if (change.state) {
            moves.push_back(&change);
        }
    }
    std::ranges::stable_sort(moves, {}, [](const ObjectChange* change) { return change->state->index; });
    for (const ObjectChange* move : moves) {
        GameObject* parent = nullptr;
        if (move->state->parent) {
            const auto it = objects.find(move->state->parent);
            if (it == objects.end()) {
                return Error(ErrorCode::NotFound,
                             std::format("the parent {} does not exist", move->state->parent.toString()));
            }
            parent = it->second;
        }
        MUTT_TRY(objects.at(move->id)->setParent(parent, Keep::Local, static_cast<int>(move->state->index)));
    }

    // References can point to anything that was just created.
    for (const PendingComponent& item : pending) {
        requester = std::format("{} on \"{}\"", item.component->typeName(), item.component->gameObject().name());
        MUTT_TRY(changeProperties(*item.component, *item.properties));
    }
    for (const auto& root : scene.roots_) {
        root->updateActiveInHierarchy();
    }
    world.orderByTree();
    return {};
}

Result<void> SceneReader::changeObject(GameObject& object, const Object& data) {
    static const Object noProperties;
    static const collie::Array noComponents;
    const auto flag = [&](std::string_view key, bool fallback) {
        const Value* value = data.find(key);
        return value && value->asBool() ? *value->asBool() : fallback;
    };
    const std::string* name = textOf(data, "name");
    object.name_ = name ? *name : "GameObject";
    object.active_ = flag("active", true);
    object.runWhilePaused_ = flag("runWhilePaused", false);
    object.persistent_ = flag("persistent", false);
    setLink(object, data);
    const Value* transform = data.find("transform");
    pending.push_back({&object.transform(), transform && transform->asObject() ? transform->asObject() : &noProperties});

    const Value* listed = data.find("components");
    const collie::Array& list = listed && listed->asArray() ? *listed->asArray() : noComponents;
    std::vector<Id64> order;
    for (const Value& item : list) {
        const Object* entry = item.asObject();
        const std::string* text = entry ? textOf(*entry, "id") : nullptr;
        order.push_back(text ? Id64::parse(*text).value_or(Id64{}) : Id64{});
    }
    // The state is complete, so a component may go even if another one that also goes needs it.
    std::vector<std::unique_ptr<Component>> removed;
    for (auto& component : object.components_) {
        if (std::ranges::find(order, component->fileId()) == order.end()) {
            components.erase(component->fileId());
            removed.push_back(std::move(component));
        }
    }
    std::erase(object.components_, nullptr);
    scene.world().release({}, std::move(removed));

    for (std::size_t i = 0; i < list.size(); ++i) {
        const auto it = components.find(order[i]);
        if (it == components.end()) {
            MUTT_TRY(createComponent(object, list[i]));
            continue;
        }
        const Object& entry = *list[i].asObject();
        const Value* enabled = entry.find("enabled");
        const Value* properties = entry.find("properties");
        it->second->prefabId_ = idIn(entry, prefabIdKey);
        it->second->enabled_ = !enabled || !enabled->asBool() || *enabled->asBool();
        pending.push_back({it->second, properties && properties->asObject() ? properties->asObject() : &noProperties});
    }
    std::ranges::sort(object.components_, {}, [&](const std::unique_ptr<Component>& component) {
        return std::ranges::find(order, component->fileId()) - order.begin();
    });
    return {};
}

Result<void> SceneReader::changeProperties(Component& component, const Object& values) {
    const collie::TypeInfo* type = component.type();
    if (!type) {
        static_cast<UnknownComponent&>(component).properties = values;
        return {};
    }
    MUTT_TRY_ASSIGN(const Object current, SceneWriter(scene, SceneWriter::Form::State).properties(component));
    void* pointer = collie::TypeInfo::pointer(component);
    for (const collie::Property& property : type->properties) {
        if (property.readOnly || property.transient) {
            continue;
        }
        const Value* wanted = values.find(property.name);
        const Value* present = current.find(property.name);
        if (wanted ? present && *wanted == *present : !present) {
            continue;
        }
        collie::Var var = property.defaultValue;
        if (wanted) {
            MUTT_TRY_ASSIGN(var, collie::fromValue(property.type, *wanted, this));
        }
        if (auto result = property.set(pointer, std::move(var)); !result) {
            return std::move(result).error().withContext(std::format("{}: {}", requester, property.name));
        }
    }
    component.unknownProperties_ = {};
    for (const auto& [name, value] : values) {
        if (!type->findProperty(name) && !(component.ownProperties() && name == ownPropertiesKey)) {
            component.unknownProperties_.set(name, value);
        }
    }
    setOwnProperties(component, values);
    return {};
}

}  // namespace mutt::corgi
