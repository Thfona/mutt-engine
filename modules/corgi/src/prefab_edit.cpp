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

Object* findInTree(Object& object, Id64 id) {
    if (idIn(object) == id) {
        return &object;
    }
    if (Value* children = object.find("children"); children && children->asArray()) {
        for (Value& child : *children->asArray()) {
            if (Object* found = child.asObject() ? findInTree(*child.asObject(), id) : nullptr) {
                return found;
            }
        }
    }
    return nullptr;
}

// Among the objects that the instances in this list add to themselves.
Object* findAddedObject(Array& objects, Id64 id) {
    for (Value& item : objects) {
        Value* prefab = item.asObject()->find("prefab");
        Value* added = prefab && prefab->asObject() ? prefab->asObject()->find("added") : nullptr;
        if (!added || !added->asArray()) {
            continue;
        }
        for (Value& entry : *added->asArray()) {
            Value* content = entry.asObject() ? entry.asObject()->find("object") : nullptr;
            if (Object* found = content && content->asObject() ? findInTree(*content->asObject(), id) : nullptr) {
                return found;
            }
        }
    }
    return nullptr;
}

// Whether every reference leads to something in the file. What is inside an instance is not checked further.
bool isClosed(Value& content, Array& objects) {
    bool closed = true;
    forEachReference(content, [&](Value& reference) {
        Object& data = *reference.asObject();
        const std::vector<Id64> path = readPath(*data.find("$object"));
        Object* target = path.empty() ? nullptr : findObject(objects, path.front());
        target = target || path.empty() ? target : findAddedObject(objects, path.front());
        const bool isInstance = target && target->contains("prefab");
        const Value* component = data.find("component");
        closed = closed && target && (isInstance || path.size() == 1) &&
                 (isInstance || !component || findComponent(*target, parseId(*component)));
    });
    return closed;
}

// Moves entries of a scene file into the objects of a prefab.
class Merger {
public:
    // The path leads from the scene to the instance of this prefab, with one ID for each level.
    Merger(const Object& file, const Object& flat, std::vector<Id64> path)
        : objects(listIn(file, "objects")), path_(std::move(path)), instance_(idAt(path_)) {
        root_ = idIn(*findPrefabRoot(file));
        for (const Value& item : listIn(flat, "objects")) {
            const Object& object = *item.asObject();
            known_.insert(idIn(object));
            parents_.emplace_back(idIn(object), idIn(object, "parent"));
            if (const Value* inside = object.find(pathKey)) {
                known_.insert(readPath(*inside).back());
            }
            for (const Value& component : listIn(object, "components")) {
                known_.insert(component.asObject() ? innerIdOf(*component.asObject()) : Id64{});
            }
        }
    }

    // Returns the content that came from the scene, to check its references once everything is there.
    Value merge(const PrefabDifference& difference) {
        const Object& entry = *difference.entry.asObject();
        std::vector<Id64> target = pathIn(entry, "target");
        target.erase(target.begin(), target.begin() + static_cast<std::ptrdiff_t>(path_.size() - 1));
        const Place place = find(target);
        if (!place.object) {
            return {};  // it is in something that was removed by another difference
        }
        const Id64 component = idIn(entry, "component");
        switch (difference.kind) {
        case Kind::Property: {
            Value value = *entry.find("value");
            localize(value);
            change(place, component, *entry.find("property")->asString(), value);
            return value;
        }
        case Kind::AddedComponent: {
            Value content = *entry.find("component");
            adopt(*content.asObject());
            if (place.isInstance) {
                Object item;
                item.set("target", listOf(place.inside));
                item.set("component", content);
                entriesOf(*place.object, "added").emplace_back(std::move(item));
            } else {
                componentsOf(*place.object).push_back(content);
            }
            return content;
        }
        case Kind::AddedObject: {
            Object content = *entry.find("object")->asObject();
            adoptTree(content);
            const Value result = content;
            if (place.isInstance) {
                Object item;
                item.set("target", listOf(place.inside));
                item.set("object", std::move(content));
                entriesOf(*place.object, "added").emplace_back(std::move(item));
            } else if (place.isInTree) {
                childrenOf(*place.object).emplace_back(std::move(content));
            } else {
                flattenInto(std::move(content), idIn(*place.object));
            }
            return result;
        }
        case Kind::RemovedComponent: removeComponent(place, component); return {};
        case Kind::RemovedObject: removeTree(target); return {};
        }
        return {};
    }

    Array objects;

private:
    struct Place {
        Object* object = nullptr;
        bool isInstance = false;     // the object is the entry of an instance, and the rest leads into that
        bool isInTree = false;       // it is among the objects that were added to an instance
        std::vector<Id64> inside{};  // empty for the root of the instance
    };

    static std::vector<Id64> pathIn(const Object& object, std::string_view key) {
        const Value* value = object.find(key);
        return value ? readPath(*value) : std::vector<Id64>();
    }
    static Array listOf(const std::vector<Id64>& ids) {
        Array list;
        for (const Id64 id : ids) {
            list.emplace_back(id.toString());
        }
        return list;
    }
    static Array& arrayIn(Object& object, std::string_view key) {
        Value* list = object.find(key);
        if (!list || !list->asArray()) {
            list = &object.set(key, Array());
        }
        return *list->asArray();
    }
    static Array& componentsOf(Object& object) { return arrayIn(object, "components"); }
    static Array& childrenOf(Object& object) { return arrayIn(object, "children"); }
    // The differences of an instance from its prefab.
    static Array& entriesOf(Object& instance, std::string_view key) {
        return arrayIn(*instance.find("prefab")->asObject(), key);
    }

    Place find(const std::vector<Id64>& target) {
        const Id64 first = target.empty() ? root_ : target.front();
        if (Object* object = findObject(objects, first)) {
            return object->contains("prefab") ? Place{object, true, false, {target.begin() + 1, target.end()}}
                                              : Place{object};
        }
        if (Object* added = findAddedObject(objects, first)) {
            return {added, false, true};
        }
        return {};
    }

    static bool isAbout(const Value& item, const std::vector<Id64>& target, Id64 component) {
        const Object* entry = item.asObject();
        return entry && pathIn(*entry, "target") == target && idIn(*entry, "component") == component;
    }

    // A component that the outer prefab adds to an instance inside it.
    static Object* findAdded(const Place& place, Id64 component) {
        for (Value& item : entriesOf(*place.object, "added")) {
            Object* entry = item.asObject();
            Value* content = entry ? entry->find("component") : nullptr;
            if (content && content->asObject() && idIn(*content->asObject()) == component &&
                pathIn(*entry, "target") == place.inside) {
                return content->asObject();
            }
        }
        return nullptr;
    }

    void change(const Place& place, Id64 component, const std::string& name, const Value& value) {
        if (!place.isInstance) {
            if (Object* owner = component ? findComponent(*place.object, component) : place.object) {
                setProperty(*owner, component != Id64{}, name, value);
            }
            return;
        }
        if (Object* added = component ? findAdded(place, component) : nullptr) {
            setProperty(*added, true, name, value);
            return;
        }
        if (!component && place.inside.empty() && (name == "name" || name == "position" || name == "rotation")) {
            setProperty(*place.object, false, name, value);  // these belong to the instance itself
            return;
        }
        Array& overrides = entriesOf(*place.object, "overrides");
        for (Value& item : overrides) {
            if (isAbout(item, place.inside, component) && textIn(*item.asObject(), "property", "") == name) {
                item.asObject()->set("value", value);
                return;
            }
        }
        Object entry;
        entry.set("target", listOf(place.inside));
        if (component) {
            entry.set("component", component.toString());
        }
        entry.set("property", name);
        entry.set("value", value);
        overrides.emplace_back(std::move(entry));
    }

    static void removeComponent(const Place& place, Id64 component) {
        const auto isIt = [&](const Value& item) { return item.asObject() && idIn(*item.asObject()) == component; };
        if (!place.isInstance) {
            std::erase_if(componentsOf(*place.object), isIt);
            return;
        }
        if (findAdded(place, component)) {
            std::erase_if(entriesOf(*place.object, "added"), [&](const Value& item) {
                const Value* content = item.asObject() ? item.asObject()->find("component") : nullptr;
                return content && isIt(*content);
            });
            return;
        }
        std::erase_if(entriesOf(*place.object, "overrides"),
                      [&](const Value& item) { return isAbout(item, place.inside, component); });
        Object entry;
        entry.set("target", listOf(place.inside));
        entry.set("component", component.toString());
        entriesOf(*place.object, "removed").emplace_back(std::move(entry));
    }

    // What the prefab does not have yet gets the ID that leads to the one in the scene.
    Id64 inPrefab(Id64 id) const { return known_.contains(id) ? id : idInPrefab(instance_, id); }

    void localize(Value& value) const {
        forEachReference(value, [&](Value& reference) {
            Object& data = *reference.asObject();
            std::vector<Id64> path = readPath(*data.find("$object"));
            const bool leadsHere = path.size() >= path_.size() && std::equal(path_.begin(), path_.end(), path.begin());
            // The path to an object that the scene added does not say on which level it is. If it is not in this prefab
            // in the end, the reference is refused.
            const bool isAdded = !leadsHere && path.size() == 2 && path.front() == path_.front();
            const bool inside = leadsHere || isAdded;
            const std::size_t known = leadsHere ? path_.size() : isAdded ? 1 : path.size();
            path.erase(path.begin(), path.begin() + static_cast<std::ptrdiff_t>(known));
            if (path.size() > 1) {
                data.set("$object", listOf(path));
            } else {
                // An object outside keeps an ID that the prefab does not have.
                const Id64 target = !inside ? Id64{} : path.empty() ? root_ : inPrefab(path.front());
                data.set("$object", target.toString());
            }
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

    void adoptTree(Object& object) const {
        object.set("id", idInPrefab(instance_, idIn(object)).toString());
        for (Value& component : componentsOf(object)) {
            adopt(*component.asObject());
        }
        if (object.contains("children")) {
            for (Value& child : childrenOf(object)) {
                adoptTree(*child.asObject());
            }
        }
    }

    void flattenInto(Object object, Id64 parent) {
        const Array children = listIn(object, "children");
        const Id64 id = idIn(object);
        object.erase("children");
        object.set("parent", parent.toString());
        objects.emplace_back(std::move(object));
        for (const Value& child : children) {
            flattenInto(*child.asObject(), id);
        }
    }

    // With everything below it, also what is inside instances.
    void removeTree(const std::vector<Id64>& target) {
        const Id64 id = idAt(target);
        std::unordered_set<Id64> gone{id};
        for (bool changed = true; changed;) {
            changed = false;
            for (const auto& [object, parent] : parents_) {
                changed = (gone.contains(parent) && gone.insert(object).second) || changed;
            }
        }
        const auto isGone = [&](const Object& object) {
            return gone.contains(idIn(object)) || gone.contains(idAt(pathIn(object, "parent")));
        };
        std::erase_if(objects, [&](const Value& item) { return isGone(*item.asObject()); });
        for (Value& item : objects) {
            Object& instance = *item.asObject();
            if (!instance.contains("prefab")) {
                continue;
            }
            bool isInside = false;
            const auto flatId = [&](std::vector<Id64> target) {
                target.insert(target.begin(), idIn(instance));
                return idAt(target);
            };
            for (const char* key : {"overrides", "added", "removed"}) {
                std::erase_if(entriesOf(instance, key), [&](const Value& entry) {
                    return entry.asObject() && gone.contains(flatId(pathIn(*entry.asObject(), "target")));
                });
            }
            for (Value& added : entriesOf(instance, "added")) {
                if (Value* content = added.asObject()->find("object"); content && content->asObject()) {
                    isInside = removeInTree(*content->asObject(), id) || isInside;
                }
            }
            isInside = std::erase_if(entriesOf(instance, "added"), [&](const Value& added) {
                const Value* content = added.asObject()->find("object");
                return content && content->asObject() && idIn(*content->asObject()) == id;
            }) != 0 || isInside;
            if (isInside) {
                continue;
            }
            if (target.size() > 1 && target.front() == idIn(instance)) {
                // It came with the prefab of this instance, so it has to be named.
                Object entry;
                entry.set("target", listOf({target.begin() + 1, target.end()}));
                entriesOf(instance, "removed").emplace_back(std::move(entry));
            }
        }
    }

    static bool removeInTree(Object& object, Id64 id) {
        if (!object.contains("children")) {
            return false;
        }
        Array& children = childrenOf(object);
        bool removed = std::erase_if(children, [&](const Value& child) { return idIn(*child.asObject()) == id; }) != 0;
        for (Value& child : children) {
            removed = removeInTree(*child.asObject(), id) || removed;
        }
        return removed;
    }

    std::vector<Id64> path_;
    Id64 instance_;
    Id64 root_;
    std::unordered_set<Id64> known_;
    std::vector<std::pair<Id64, Id64>> parents_;  // of every object of the flat file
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
                add(item, path.empty() ? root.prefabId_ : idAt(readPath(*item.find("target"))));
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
                    object.components_, [&](const auto& other) {
                        return other->prefabId_ && writer.innerId(root, other->prefabId_) == id && !other->isDestroyed();
                    });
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
                if (innerIdOf(*component.asObject()) == id) {
                    found.name = textIn(*component.asObject(), "type", "");
                }
            }
        });
        return result;
    }

    static Result<std::vector<InsideChange>> changesInside(const GameObject& root) {
        std::vector<InsideChange> result;
        const PrefabLink& link = *root.prefab();
        if (!link.file || !link.asset) {
            return result;
        }
        MUTT_TRY_ASSIGN(const auto flat, flatten(root.scene().world().assets(), link.asset));
        if (flat->parts.empty()) {
            return result;
        }
        const SceneWriter writer(root.scene());
        const SceneWriter::Parts& parts = writer.partsOf(root);
        struct Visit {
            labrador::AssetRef<PrefabAsset> prefab;
            std::vector<Id64> path;  // to it, from the prefab of the instance
        };
        // From the outside to the inside, because the outermost change counts.
        std::vector<Visit> visits{{link.asset, {}}};
        for (std::size_t next = 0; next < visits.size(); ++next) {
            const auto [prefab, path] = visits[next];
            for (const Value& item : listIn(*prefab->file, "objects")) {
                const Value* nested = item.asObject()->find("prefab");
                if (!nested) {
                    continue;
                }
                std::vector<Id64> inside = path;
                inside.push_back(idIn(*item.asObject()));
                for (const Value& change : listIn(*nested->asObject(), "overrides")) {
                    const Object& entry = *change.asObject();
                    std::vector<Id64> target = inside;
                    if (const Value* listed = entry.find("target")) {
                        const std::vector<Id64> rest = readPath(*listed);
                        target.insert(target.end(), rest.begin(), rest.end());
                    }
                    const auto part = parts.find(idAt(target));
                    if (part == parts.end()) {
                        continue;
                    }
                    InsideChange found{part->second->fileId(), {}, textIn(entry, "property", ""), prefab.path()};
                    if (const Id64 id = idIn(entry, "component")) {
                        for (const auto& component : part->second->components_) {
                            if (component->prefabId_ && writer.innerId(root, component->prefabId_) == id) {
                                found.component = component->fileId();
                            }
                        }
                    }
                    const bool isKnown = std::ranges::any_of(result, [&](const InsideChange& other) {
                        return other.object == found.object && other.component == found.component &&
                               other.property == found.property;
                    });
                    if (!isKnown && (found.component || !entry.contains("component"))) {
                        result.push_back(std::move(found));
                    }
                }
                const auto reference = collie::readAssetReference(*nested->asObject()->find("asset"));
                const auto inner = reference ? root.scene().world().assets().load<PrefabAsset>(*reference, root.name())
                                             : labrador::AssetRef<PrefabAsset>();
                if (inner) {
                    visits.push_back({inner, inside});
                }
            }
        }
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
        World& world = root.scene().world();
        MUTT_TRY_ASSIGN(const auto flat, flatten(world.assets(), prefab));
        const Id64 instance = root.fileId();
        const Id64 rootId = idIn(*findPrefabRoot(*flat->file));
        const SceneWriter writer(root.scene());
        // The IDs come first, because instances inside lose their own links.
        struct Ids {
            GameObject* object;
            Id64 id;
            Id64 parent;
            std::vector<Id64> components;
        };
        std::vector<Ids> all;
        const auto collect = [&](const auto& self, GameObject& object, const GameObject* inner, Id64 parent) -> void {
            inner = &object != &root && object.prefab() ? &object : inner;
            // What came from a prefab inside gets the ID that it has in the flat file.
            const Id64 outer = inner ? idInPrefab(instance, inner->fileId()) : Id64{};
            const auto part = inner ? writer.partsOf(*inner).find(object.prefabId_) : SceneWriter::Parts::const_iterator();
            const bool isPart = inner && part != writer.partsOf(*inner).end() && part->second == &object;
            Ids& ids = all.emplace_back(Ids{&object, {}, parent, {}});
            ids.id = &object == &root                ? rootId
                     : isPart && &object != inner ? idInInstance(outer, object.prefabId_)
                                                  : idInPrefab(instance, object.fileId());
            for (const auto& component : object.components_) {
                ids.components.push_back(isPart && component->prefabId_ ? idInInstance(outer, component->prefabId_)
                                                                        : idInPrefab(instance, component->fileId()));
            }
            const Id64 id = ids.id;
            for (const auto& child : object.children_) {
                self(self, *child, inner, id);
            }
        };
        collect(collect, root, nullptr, {});
        for (const Ids& ids : all) {
            ids.object->prefab_.reset();
            ids.object->prefabId_ = ids.id;
            ids.object->prefabParent_ = ids.parent;
            for (std::size_t i = 0; i < ids.components.size(); ++i) {
                ids.object->components_[i]->prefabId_ = ids.components[i];
            }
        }
        root.prefab_ = std::make_unique<PrefabLink>();
        root.prefab_->asset = prefab;
        root.prefab_->file = flat->file;
        root.prefab_->version = flat->version;
        world.prefabVersions_.emplace(flat->version, flat->file);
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

Result<std::vector<InsideChange>> findChangesInside(const GameObject& instance) {
    MUTT_ASSERT_MSG(instance.prefab(), "the object is not a prefab instance");
    return PrefabEdits::changesInside(instance);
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
            if (outdated || !link || !link->asset) {
                return;
            }
            const auto flat = flatten(scene.world().assets(), link->asset);
            outdated = flat ? (*flat)->version != link->version : link->file != nullptr;
        });
    }
    return outdated;
}

namespace {

const Object* findFlat(const Object& file, Id64 id) {
    for (const Value& item : listIn(file, "objects")) {
        if (idIn(*item.asObject()) == id) {
            return item.asObject();
        }
    }
    return nullptr;
}

// Where a difference can go, with the path to the instance of each prefab, starting in the scene.
struct Level {
    labrador::AssetRef<PrefabAsset> prefab;
    std::vector<Id64> path;
};
std::vector<Level> levelsOf(const GameObject& instance, const PrefabDifference& difference) {
    const PrefabLink& link = *instance.prefab();
    std::vector<Level> levels{{link.asset, {instance.fileId()}}};
    const Object& entry = *difference.entry.asObject();
    const Value* listed = entry.find("target");
    const std::vector<Id64> target = listed ? readPath(*listed) : std::vector<Id64>();
    for (std::size_t i = 1; i <= target.size() && link.file; ++i) {
        const Object* object = findFlat(*link.file, idAt(std::span(target).first(i)));
        const Value* asset = object ? object->find(nestedKey) : nullptr;
        const auto reference = asset ? collie::readAssetReference(*asset) : Error(ErrorCode::NotFound, "");
        // Some of what an instance has is never a matter of its own prefab.
        const bool isOwn = i == target.size() &&
                           (difference.kind == Kind::RemovedObject ||
                            (difference.kind == Kind::Property && !entry.contains("component") &&
                             (difference.property == "name" || difference.property == "position" ||
                              difference.property == "rotation" || difference.property == "persistent")));
        if (!reference || isOwn) {
            break;
        }
        std::vector<Id64> path = levels.front().path;
        path.insert(path.end(), target.begin(), target.begin() + static_cast<std::ptrdiff_t>(i));
        levels.push_back({instance.world().assets().load<PrefabAsset>(*reference, instance.name()), std::move(path)});
    }
    return levels;
}

}  // namespace

std::vector<labrador::AssetRef<PrefabAsset>> prefabsOf(const GameObject& instance, const PrefabDifference& difference) {
    MUTT_ASSERT_MSG(instance.prefab(), "the object is not a prefab instance");
    std::vector<labrador::AssetRef<PrefabAsset>> prefabs;
    for (Level& level : levelsOf(instance, difference)) {
        prefabs.push_back(std::move(level.prefab));
    }
    return prefabs;
}

Result<void> checkNesting(labrador::AssetManager& assets, const std::string& outer,
                          const labrador::AssetRef<PrefabAsset>& inner) {
    if (!inner) {
        return Error(ErrorCode::NotFound, "the prefab did not load");
    }
    const auto refuse = [&] {
        return Error(ErrorCode::InvalidArgument,
                     std::format("{} cannot be placed in {}, which would then contain itself", inner.path(), outer));
    };
    if (inner.path() == outer) {
        return refuse();
    }
    MUTT_TRY_ASSIGN(const auto flat, flatten(assets, inner));
    if (flat->levels + 1 > maximumPrefabLevels) {
        return Error(ErrorCode::InvalidArgument, std::format("{} already has {} levels of prefabs, which is the most",
                                                             inner.path(), flat->levels));
    }
    const bool contains =
        std::ranges::any_of(flat->parts, [&](const auto& part) { return part.first.path() == outer; });
    return contains ? Result<void>(refuse()) : Result<void>();
}

Result<AppliedDifferences> applyDifferences(const GameObject& instance, std::span<const PrefabDifference> differences,
                                            std::size_t level) {
    const PrefabLink* link = instance.prefab();
    if (!link || !link->file) {
        return Error(ErrorCode::NotFound, std::format("the prefab of \"{}\" did not load", instance.name()));
    }
    Level chosen{link->asset, {instance.fileId()}};
    for (std::size_t i = 0; i < differences.size() && level != 0; ++i) {
        std::vector<Level> levels = levelsOf(instance, differences[i]);
        if (level >= levels.size() || (i != 0 && levels[level].path != chosen.path)) {
            return Error(ErrorCode::InvalidArgument, "these changes do not belong to the same prefab");
        }
        chosen = std::move(levels[level]);
    }
    if (!chosen.prefab) {
        return Error(ErrorCode::NotFound, chosen.prefab.path() + " did not load");
    }
    MUTT_TRY_ASSIGN(const auto flat, flatten(instance.world().assets(), chosen.prefab));
    // Without prefabs inside, the version that the instance was built from is enough.
    const bool isFlat = flat->parts.empty() && level == 0;
    const Object& flatFile = isFlat ? *link->file : *flat->file;
    const Object& source = isFlat ? *link->file : *chosen.prefab->file;
    AppliedDifferences result;
    result.applied.assign(differences.begin(), differences.end());
    // Leaving one out can break another one that refers to it, so this is repeated.
    while (true) {
        Merger merger(source, flatFile, chosen.path);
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
    std::unordered_set<Id64> instances;
    forEachInTree(root, [&](const GameObject& object) {
        objects.insert(object.fileId());
        if (&object != &root && object.prefab()) {
            instances.insert(object.fileId());
        }
        for (const Component* component : object.allComponents()) {
            components.insert(component->fileId());
        }
    });
    SceneWriter writer(root.scene());
    writer.baked = &root;
    const auto inPrefab = [&](Id64 id) { return id == instance ? rootId : idInPrefab(instance, id); };
    // The first ID is that of an object of the scene. Those after it lead into an instance, and stay.
    const auto pathInPrefab = [&](const Value& path) {
        Value translated = path;
        Value& first = translated.asArray() ? translated.asArray()->front() : translated;
        first = Value(inPrefab(parseId(first)).toString());
        if (translated.asArray() && translated.asArray()->size() == 2) {
            // It can also be an object that was added to the instance.
            Value& last = translated.asArray()->back();
            last = objects.contains(parseId(last)) ? Value(inPrefab(parseId(last)).toString()) : last;
        }
        return translated;
    };
    // Returns whether something was cleared.
    const auto translate = [&](Value& value) {
        bool cleared = false;
        forEachReference(value, [&](Value& reference) {
            Object& target = *reference.asObject();
            const std::vector<Id64> path = readPath(*target.find("$object"));
            const Value* part = target.find("component");
            const Id64 component = part ? parseId(*part) : Id64{};
            // The component of an instance has the ID that it has in its prefab, so it cannot be checked here.
            const bool isKnown = !part || path.size() > 1 || instances.contains(path.front()) ||
                                 components.contains(component);
            if (!objects.contains(path.front()) || !isKnown) {
                reference = Value();
                cleared = true;
                return;
            }
            target.set("$object", pathInPrefab(*target.find("$object")));
            if (part) {
                target.set("component", (components.contains(component) ? inPrefab(component) : component).toString());
            }
        });
        return cleared;
    };
    const auto translateComponent = [&](Object& component, const std::string& owner) {
        component.set("id", inPrefab(idIn(component)).toString());
        for (auto& [name, value] : *component.find("properties")->asObject()) {
            if (translate(value)) {
                result.cleared.push_back(std::format("{}.{} on \"{}\"", textIn(component, "type", ""), name, owner));
            }
        }
    };
    const auto translateTree = [&](const auto& self, Object& object) -> void {
        object.set("id", inPrefab(idIn(object)).toString());
        for (Value& item : *object.find("components")->asArray()) {
            translateComponent(*item.asObject(), textIn(object, "name", "GameObject"));
        }
        if (Value* children = object.find("children")) {
            for (Value& child : *children->asArray()) {
                self(self, *child.asObject());
            }
        }
    };

    MUTT_TRY_ASSIGN(Array list, writer.tree(root));
    for (Value& item : list) {
        Object& data = *item.asObject();
        const bool isRoot = idIn(data) == instance;
        if (isRoot) {
            data.erase("parent");
            if (Value* transform = data.find("transform")) {
                transform->asObject()->erase("position");
                transform->asObject()->erase("rotation");
                if (transform->asObject()->empty()) {
                    data.erase("transform");
                }
            }
        } else {
            data.set("parent", pathInPrefab(*data.find("parent")));
        }
        const Value* prefab = data.find("prefab");
        if (!prefab) {
            translateTree(translateTree, data);
            continue;
        }
        const std::string name = textIn(data, "name", "GameObject");
        data.set("id", inPrefab(idIn(data)).toString());
        Object& differences = *data.find("prefab")->asObject();
        for (Value& entry : *differences.find("overrides")->asArray()) {
            Value* value = entry.asObject()->find("value");
            if (value && translate(*value)) {
                result.cleared.push_back(std::format("{} on \"{}\"", textIn(*entry.asObject(), "property", ""), name));
            }
        }
        for (Value& entry : *differences.find("added")->asArray()) {
            if (Value* component = entry.asObject()->find("component")) {
                translateComponent(*component->asObject(), name);
            } else if (Value* object = entry.asObject()->find("object")) {
                translateTree(translateTree, *object->asObject());
            }
        }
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
