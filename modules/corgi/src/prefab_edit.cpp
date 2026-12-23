#include "mutt/corgi/prefab_edit.h"

#include <algorithm>
#include <format>
#include <optional>
#include <unordered_map>
#include <unordered_set>

#include "mutt/collie/serialize.h"
#include "mutt/corgi/world.h"
#include "prefab_file.h"
#include "scene_reader.h"
#include "scene_writer.h"

namespace mutt::corgi {
namespace {

using collie::Array;
using collie::Object;
using collie::Value;
using Kind = PrefabDifference::Kind;

std::string textIn(const Object& object, std::string_view key, std::string fallback) {
    const Value* value = object.find(key);
    return value && value->asString() ? *value->asString() : std::move(fallback);
}

Id64 parseId(const Value& value) {
    return value.asString() ? Id64::parse(*value.asString()).value_or(Id64{}) : Id64{};
}

// Calls the function for every reference to an object. It may change the value.
void forEachReference(Value& value, const auto& function) {
    if (Array* list = value.asArray()) {
        for (Value& item : *list) {
            forEachReference(item, function);
        }
    } else if (Object* object = value.asObject()) {
        if (object->contains("$object")) {
            function(value);
            return;
        }
        for (auto& [key, item] : *object) {
            forEachReference(item, function);
        }
    }
}

// --- Data of a prefab file ---

Object* findObject(Array& objects, Id64 id) {
    for (Value& item : objects) {
        if (Object* object = item.asObject(); object && idIn(*object) == id) {
            return object;
        }
    }
    return nullptr;
}

Object* findComponent(Object& object, Id64 id) {
    Value* list = object.find("components");
    if (list && list->asArray()) {
        for (Value& item : *list->asArray()) {
            if (Object* component = item.asObject(); component && idIn(*component) == id) {
                return component;
            }
        }
    }
    return nullptr;
}

// Whether every reference leads to something in the file.
bool isClosed(Value& content, Array& objects) {
    bool closed = true;
    forEachReference(content, [&](Value& reference) {
        Object& data = *reference.asObject();
        Object* target = findObject(objects, parseId(*data.find("$object")));
        const Value* component = data.find("component");
        closed = closed && target && (!component || findComponent(*target, parseId(*component)));
    });
    return closed;
}

// Moves entries of a scene file into the objects of a prefab.
class Merger {
public:
    Merger(const Object& file, Id64 instance) : objects(listIn(file, "objects")), instance_(instance) {
        root_ = idIn(*findPrefabRoot(file));
        for (const Value& item : objects) {
            known_.insert(idIn(*item.asObject()));
            for (const Value& component : listIn(*item.asObject(), "components")) {
                known_.insert(component.asObject() ? idIn(*component.asObject()) : Id64{});
            }
        }
    }

    // Returns the content that came from the scene, to check its references once everything is there.
    Value merge(const PrefabDifference& difference) {
        const Object& entry = *difference.entry.asObject();
        const Array& path = listIn(entry, "target");
        const Id64 id = path.empty() ? root_ : parseId(path.front());
        Object* target = findObject(objects, id);
        if (!target) {
            return {};  // it is in something that was removed by another difference
        }
        switch (difference.kind) {
        case Kind::Property: {
            Value value = *entry.find("value");
            localize(value);
            const Id64 component = idIn(entry, "component");
            Object* owner = component ? findComponent(*target, component) : target;
            if (owner) {
                setProperty(*owner, component != Id64{}, *entry.find("property")->asString(), value);
            }
            return value;
        }
        case Kind::AddedComponent: {
            Value component = *entry.find("component");
            adopt(*component.asObject());
            componentsOf(*target).push_back(component);
            return component;
        }
        case Kind::AddedObject: {
            Array added;
            addObject(*entry.find("object")->asObject(), id, added);
            objects.insert(objects.end(), added.begin(), added.end());
            return Value(std::move(added));
        }
        case Kind::RemovedComponent:
            std::erase_if(componentsOf(*target), [&](const Value& item) {
                return item.asObject() && idIn(*item.asObject()) == idIn(entry, "component");
            });
            return {};
        case Kind::RemovedObject: removeTree(id); return {};
        }
        return {};
    }

    Array objects;

private:
    static Array& componentsOf(Object& object) {
        Value* list = object.find("components");
        if (!list || !list->asArray()) {
            list = &object.set("components", Array());
        }
        return *list->asArray();
    }

    // What the prefab does not have yet gets the ID that leads to the one in the scene.
    Id64 inPrefab(Id64 id) const { return known_.contains(id) ? id : idInPrefab(instance_, id); }

    void localize(Value& value) const {
        forEachReference(value, [&](Value& reference) {
            Object& data = *reference.asObject();
            const Value& path = *data.find("$object");
            const Array list = path.asArray() ? *path.asArray() : Array{path};
            const bool inside = !list.empty() && parseId(list.front()) == instance_;
            // An object outside keeps an ID that the prefab does not have.
            const Id64 target = !inside ? Id64{} : list.size() == 1 ? root_ : inPrefab(parseId(list.back()));
            data.set("$object", target.toString());
            if (const Value* component = data.find("component")) {
                data.set("component", inPrefab(parseId(*component)).toString());
            }
        });
    }

    void adopt(Object& component) const {
        component.set("id", idInPrefab(instance_, idIn(component)).toString());
        if (Value* properties = component.find("properties")) {
            localize(*properties);
        }
    }

    void addObject(Object object, Id64 parent, Array& added) const {
        const Id64 id = idInPrefab(instance_, idIn(object));
        const Array children = listIn(object, "children");
        object.erase("children");
        object.set("id", id.toString());
        object.set("parent", parent.toString());
        for (Value& component : componentsOf(object)) {
            adopt(*component.asObject());
        }
        added.emplace_back(std::move(object));
        for (const Value& child : children) {
            addObject(*child.asObject(), id, added);
        }
    }

    void removeTree(Id64 id) {
        std::vector<Id64> gone{id};
        for (std::size_t i = 0; i < gone.size(); ++i) {
            for (const Value& item : objects) {
                if (idIn(*item.asObject(), "parent") == gone[i]) {
                    gone.push_back(idIn(*item.asObject()));
                }
            }
        }
        std::erase_if(objects, [&](const Value& item) {
            return std::ranges::find(gone, idIn(*item.asObject())) != gone.end();
        });
    }

    Id64 instance_;
    Id64 root_;
    std::unordered_set<Id64> known_;
};

}  // namespace

// Reads what only edit mode remembers.
struct PrefabEdits {
    static Result<std::vector<PrefabDifference>> find(const GameObject& root) {
        std::vector<PrefabDifference> result;
        const PrefabLink& link = *root.prefab();
        if (!link.file) {
            return result;
        }
        const SceneWriter writer(root.scene());
        MUTT_TRY_ASSIGN(const Object entry, writer.instanceEntry(root));
        const SceneWriter::Parts& parts = writer.partsOf(root);
        const Object& prefab = *entry.find("prefab")->asObject();
        const auto original = [&](Id64 id) {
            for (const Value& item : listIn(*link.file, "objects")) {
                if (idIn(*item.asObject()) == id) {
                    return item.asObject();
                }
            }
            return static_cast<const Object*>(nullptr);
        };
        // Those at the end refer to nothing.
        const auto each = [&](const char* key, const Array& unused, const auto& add) {
            const Array& list = listIn(prefab, key);
            for (std::size_t i = 0; i + unused.size() < list.size(); ++i) {
                const Object& item = *list[i].asObject();
                const Array& path = listIn(item, "target");
                add(item, path.empty() ? root.prefabId_ : parseId(path.front()));
                result.back().entry = list[i];
            }
        };
        each("overrides", link.unusedOverrides, [&](const Object& item, Id64 target) {
            const GameObject& object = *parts.at(target);
            PrefabDifference& found = result.emplace_back();
            found.object = object.fileId();
            found.property = textIn(item, "property", "");
            if (const Id64 id = idIn(item, "component")) {
                const auto component = std::ranges::find_if(
                    object.components_, [&](const auto& other) { return other->prefabId_ == id && !other->isDestroyed(); });
                found.component = (*component)->fileId();
                found.name = (*component)->typeName();
            }
        });
        each("added", link.unusedAdded, [&](const Object& item, Id64 target) {
            PrefabDifference& found = result.emplace_back();
            const Value* component = item.find("component");
            const Object& content = *(component ? component : item.find("object"))->asObject();
            found.kind = component ? Kind::AddedComponent : Kind::AddedObject;
            found.object = component ? parts.at(target)->fileId() : idIn(content);
            found.component = component ? idIn(content) : Id64{};
            found.name = component ? textIn(content, "type", "") : textIn(content, "name", "GameObject");
        });
        each("removed", link.unusedRemoved, [&](const Object& item, Id64 target) {
            PrefabDifference& found = result.emplace_back();
            const Object* before = original(target);
            const Id64 id = idIn(item, "component");
            found.kind = id ? Kind::RemovedComponent : Kind::RemovedObject;
            const auto owner = parts.find(id ? target : before ? idIn(*before, "parent") : Id64{});
            found.object = owner != parts.end() ? owner->second->fileId() : root.fileId();
            found.name = before ? textIn(*before, "name", "GameObject") : "";
            for (const Value& component : id && before ? listIn(*before, "components") : Array()) {
                if (idIn(*component.asObject()) == id) {
                    found.name = textIn(*component.asObject(), "type", "");
                }
            }
        });
        return result;
    }

    // What has to change so that the scene is like this file.
    static Result<std::vector<ObjectChange>> changesTo(const Scene& scene, const Object& file) {
        Scene wanted(scene.world(), scene.path());
        struct Cleanup {
            Scene& scene;
            ~Cleanup() { scene.world().destroyAll(scene); }
        } cleanup{wanted};
        MUTT_TRY(SceneReader(wanted).read(file));

        struct Place {
            const GameObject* object;
            Id64 parent;
            std::size_t index;
        };
        using Places = std::unordered_map<Id64, Place>;
        std::vector<Id64> order;
        const auto placesIn = [&](const Scene& source) {
            Places places;
            const auto add = [&](const auto& self, std::span<const std::unique_ptr<GameObject>> siblings,
                                 Id64 parent) -> void {
                for (std::size_t i = 0; i < siblings.size(); ++i) {
                    places.emplace(siblings[i]->fileId(), Place{siblings[i].get(), parent, i});
                    order.push_back(siblings[i]->fileId());
                    self(self, siblings[i]->children(), siblings[i]->fileId());
                }
            };
            add(add, source.roots(), {});
            return places;
        };
        const Places before = placesIn(scene);
        const std::size_t count = order.size();
        const Places after = placesIn(wanted);

        const SceneWriter oldWriter(scene, SceneWriter::Form::State);
        const SceneWriter newWriter(wanted, SceneWriter::Form::State);
        std::vector<ObjectChange> changes;
        for (std::size_t i = 0; i < count; ++i) {
            if (!after.contains(order[i])) {
                changes.push_back({order[i], std::nullopt});
            }
        }
        for (std::size_t i = count; i < order.size(); ++i) {
            const Place& place = after.at(order[i]);
            MUTT_TRY_ASSIGN(Object data, newWriter.writeObject(*place.object));
            if (const auto old = before.find(order[i]); old != before.end() && old->second.parent == place.parent) {
                MUTT_TRY_ASSIGN(const Object oldData, oldWriter.writeObject(*old->second.object));
                if (oldData == data) {
                    continue;
                }
            }
            changes.push_back({order[i], ObjectState{place.parent, place.index, std::move(data)}});
        }
        return changes;
    }

    static Result<std::vector<ObjectChange>> changesWithout(const Scene& scene, Id64 instance,
                                                            std::span<const PrefabDifference> differences) {
        MUTT_TRY_ASSIGN(Object file, SceneWriter(scene).file());
        for (Value& item : *file.find("objects")->asArray()) {
            Value* entry = idIn(*item.asObject()) == instance ? item.asObject()->find("prefab") : nullptr;
            Object* prefab = entry ? entry->asObject() : nullptr;
            for (const char* key : {"overrides", "added", "removed"}) {
                if (prefab) {
                    std::erase_if(*prefab->find(key)->asArray(), [&](const Value& difference) {
                        return std::ranges::find(differences, difference, &PrefabDifference::entry) != differences.end();
                    });
                }
            }
        }
        return changesTo(scene, file);
    }

    static Result<void> link(GameObject& root, const labrador::AssetRef<PrefabAsset>& prefab) {
        root.prefab_ = std::make_unique<PrefabLink>();
        root.prefab_->asset = prefab;
        root.prefab_->file = prefab->file;
        root.prefab_->version = prefab->version;
        root.scene().world().prefabVersions_.emplace(prefab->version, prefab->file);
        const Id64 instance = root.fileId();
        const Id64 rootId = idIn(*findPrefabRoot(*prefab->file));
        const auto inPrefab = [&](Id64 id) { return id == instance ? rootId : idInPrefab(instance, id); };
        forEachInTree(root, [&](GameObject& object) {
            object.prefabId_ = inPrefab(object.fileId());
            object.prefabParent_ = &object == &root ? Id64{} : inPrefab(object.parent()->fileId());
            for (const auto& component : object.components_) {
                component->prefabId_ = component.get() == &object.transform() ? Id64{} : inPrefab(component->fileId());
            }
        });
        return {};
    }

    static void unlink(GameObject& root) {
        root.prefab_.reset();
        const auto clear = [](const auto& self, GameObject& object) -> void {
            object.prefabId_ = {};
            object.prefabParent_ = {};
            for (const auto& component : object.components_) {
                component->prefabId_ = {};
            }
            for (const auto& child : object.children_) {
                if (!child->prefab()) {
                    self(self, *child);
                }
            }
        };
        clear(clear, root);
    }
};

Result<std::vector<PrefabDifference>> findDifferences(const GameObject& instance) {
    MUTT_ASSERT_MSG(instance.prefab(), "the object is not a prefab instance");
    return PrefabEdits::find(instance);
}

Result<std::vector<ObjectChange>> changesToRevert(const GameObject& instance,
                                                  std::span<const PrefabDifference> differences) {
    return PrefabEdits::changesWithout(instance.scene(), instance.fileId(), differences);
}

Result<std::vector<ObjectChange>> changesToUpdate(const Scene& scene) {
    return PrefabEdits::changesWithout(scene, {}, {});
}

bool hasOutdatedInstances(const Scene& scene) {
    bool outdated = false;
    for (const auto& root : scene.roots()) {
        forEachInTree(*root, [&](const GameObject& object) {
            const PrefabLink* link = object.prefab();
            outdated = outdated || (link && link->asset && link->asset->version != link->version);
        });
    }
    return outdated;
}

Result<AppliedDifferences> applyDifferences(const GameObject& instance, std::span<const PrefabDifference> differences) {
    const PrefabLink* link = instance.prefab();
    if (!link || !link->file) {
        return Error(ErrorCode::NotFound, std::format("the prefab of \"{}\" did not load", instance.name()));
    }
    AppliedDifferences result;
    result.applied.assign(differences.begin(), differences.end());
    // Leaving one out can break another one that refers to it, so this is repeated.
    while (true) {
        Merger merger(*link->file, instance.fileId());
        std::vector<Value> contents;
        for (const PrefabDifference& difference : result.applied) {
            contents.push_back(merger.merge(difference));
        }
        std::vector<PrefabDifference> kept;
        for (std::size_t i = 0; i < contents.size(); ++i) {
            (isClosed(contents[i], merger.objects) ? kept : result.refused).push_back(result.applied[i]);
        }
        if (kept.size() < result.applied.size()) {
            result.applied = std::move(kept);
            continue;
        }
        // The prefab can refer to what is removed.
        Array all = merger.objects;
        for (Value& item : merger.objects) {
            forEachReference(item, [&](Value& reference) {
                Value copy = reference;
                if (!isClosed(copy, all)) {
                    reference = Value();
                }
            });
        }
        Object file = collie::makeFile("mutt.prefab", sceneVersion);
        file.set("objects", std::move(merger.objects));
        MUTT_TRY(checkPrefabFile(file));
        MUTT_TRY_ASSIGN(result.prefab, collie::write(std::move(file)));
        return result;
    }
}

Result<NewPrefab> makePrefab(const GameObject& root) {
    NewPrefab result;
    const Id64 instance = root.fileId();
    const Id64 rootId = Id64::random();
    std::unordered_set<Id64> objects;
    std::unordered_set<Id64> components;
    std::optional<std::string> inner;
    forEachInTree(root, [&](const GameObject& object) {
        objects.insert(object.fileId());
        for (const Component* component : object.allComponents()) {
            components.insert(component->fileId());
        }
        if (&object != &root && object.prefab()) {
            inner = object.name();
        }
    });
    if (inner) {
        return Error(ErrorCode::Unsupported,
                     std::format("\"{}\" is an instance of another prefab. A prefab cannot contain others yet, so unlink it first", *inner));
    }
    const auto inPrefab = [&](Id64 id) { return id == instance ? rootId : idInPrefab(instance, id); };
    Array list;
    std::optional<Error> error;
    forEachInTree(root, [&](const GameObject& object) {
        auto written = writeObject(object);
        if (!written) {
            error = std::move(written).error();
            return;
        }
        Object data;
        for (auto& [key, value] : *written) {
            if (key == "id") {
                data.set("id", inPrefab(object.fileId()).toString());
            } else if (key != linkKey && key != prefabIdKey && key != prefabParentKey) {
                if (&object != &root && !data.contains("parent") && (key == "transform" || key == "components")) {
                    data.set("parent", inPrefab(object.parent()->fileId()).toString());
                }
                data.set(key, std::move(value));
            }
        }
        if (Value* transform = data.find("transform"); transform && &object == &root) {
            transform->asObject()->erase("position");
            transform->asObject()->erase("rotation");
            if (transform->asObject()->empty()) {
                data.erase("transform");
            }
        }
        for (Value& item : *data.find("components")->asArray()) {
            Object& component = *item.asObject();
            component.set("id", inPrefab(idIn(component)).toString());
            component.erase(prefabIdKey);
            Object& properties = *component.find("properties")->asObject();
            for (auto& [name, value] : properties) {
                bool cleared = false;
                forEachReference(value, [&](Value& reference) {
                    Object& target = *reference.asObject();
                    const Id64 id = parseId(*target.find("$object"));
                    const Value* part = target.find("component");
                    if (!objects.contains(id) || (part && !components.contains(parseId(*part)))) {
                        reference = Value();
                        cleared = true;
                        return;
                    }
                    target.set("$object", inPrefab(id).toString());
                    if (part) {
                        target.set("component", inPrefab(parseId(*part)).toString());
                    }
                });
                if (cleared) {
                    result.cleared.push_back(std::format("{}.{} on \"{}\"", textIn(component, "type", ""), name, object.name()));
                }
            }
        }
        list.emplace_back(std::move(data));
    });
    if (error) {
        return *error;
    }
    Object file = collie::makeFile("mutt.prefab", sceneVersion);
    file.set("objects", std::move(list));
    MUTT_TRY_ASSIGN(result.text, collie::write(std::move(file)));
    return result;
}

Result<void> linkToPrefab(GameObject& object, const labrador::AssetRef<PrefabAsset>& prefab) {
    if (!prefab) {
        return Error(ErrorCode::NotFound, "the new prefab did not load");
    }
    return PrefabEdits::link(object, prefab);
}

void unlinkFromPrefab(GameObject& instance) { PrefabEdits::unlink(instance); }

Result<std::string> writePrefab(const Scene& scene) {
    MUTT_TRY_ASSIGN(Object file, SceneWriter(scene).file("mutt.prefab"));
    MUTT_TRY(checkPrefabFile(file));
    return collie::write(std::move(file));
}

}  // namespace mutt::corgi
