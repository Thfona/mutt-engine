#include "scene_writer.h"

#include <algorithm>
#include <format>

#include "mutt/corgi/world.h"
#include "prefab_file.h"
#include "scene_reader.h"

namespace mutt::corgi {
namespace {

using collie::Array;
using collie::Object;
using collie::Value;

Array idList(const std::vector<Id64>& ids) {
    Array list;
    for (const Id64 id : ids) {
        list.emplace_back(id.toString());
    }
    return list;
}

const Object& objectIn(const Object& object, std::string_view key) {
    static const Object empty;
    const Value* value = object.find(key);
    return value && value->asObject() ? *value->asObject() : empty;
}

}  // namespace

Result<std::string> SceneWriter::write() const {
    MUTT_TRY_ASSIGN(Object data, file());
    return collie::write(std::move(data));
}

Result<Object> SceneWriter::instanceEntry(const GameObject& root) const {
    Array list;
    MUTT_TRY(writeInstance(root, list));
    return std::move(*list.front().asObject());
}

Result<Array> SceneWriter::tree(const GameObject& root) const {
    Array list;
    MUTT_TRY(writeTree(root, list));
    return list;
}

Result<Object> SceneWriter::file(const char* format) const {
    Array list;
    for (const auto& root : scene.roots()) {
        MUTT_TRY(writeTree(*root, list));
    }
    Object result = collie::makeFile(format, sceneVersion);
    result.set("objects", std::move(list));
    return result;
}

Result<void> SceneWriter::writeTree(const GameObject& object, Array& list) const {
    if (object.isDestroyed()) {
        return {};
    }
    if (object.prefab() && &object != baked) {
        auto written = writeInstance(object, list);
        return written ? std::move(written)
                       : Result<void>(std::move(written).error().withContext(std::format("object \"{}\"", object.name())));
    }
    auto written = writeObject(object);
    if (!written) {
        return std::move(written).error().withContext(std::format("object \"{}\"", object.name()));
    }
    if (object.parent()) {
        const std::vector<Id64> path = pathTo(*object.parent());
        Object result;
        // The parent comes after the object's own fields and before the lists, which are long.
        for (auto& [key, value] : *written) {
            if (key == "transform" || (key == "components" && !result.contains("parent"))) {
                result.set("parent", path.size() == 1 ? Value(path.front().toString()) : Value(idList(path)));
            }
            result.set(key, std::move(value));
        }
        written = std::move(result);
    }
    list.push_back(std::move(written).value());
    for (const auto& child : object.children()) {
        MUTT_TRY(writeTree(*child, list));
    }
    return {};
}

Result<Object> SceneWriter::writeObject(const GameObject& object) const {
    Object result;
    result.set("id", object.fileId().toString());
    if (object.name() != "GameObject") {
        result.set("name", object.name());
    }
    if (!object.active()) {
        result.set("active", false);
    }
    if (object.runWhilePaused()) {
        result.set("runWhilePaused", true);
    }
    if (object.persistent()) {
        result.set("persistent", true);
    }
    MUTT_TRY_ASSIGN(Object transform, properties(object.transform()));
    if (!transform.empty()) {
        result.set("transform", std::move(transform));
    }
    if (form == Form::State) {
        if (object.prefabId_) {
            result.set(prefabIdKey, object.prefabId_.toString());
        }
        if (object.prefabParent_) {
            result.set(prefabParentKey, object.prefabParent_.toString());
        }
        if (const PrefabLink* link = object.prefab()) {
            Object data;
            MUTT_TRY_ASSIGN(Value asset, collie::toValue({.kind = collie::Kind::Asset},
                                                         collie::Var(collie::AssetPointer(link->asset.slot())), nullptr));
            data.set("asset", std::move(asset));
            data.set("missing", !link->file);
            data.set("version", Id64{link->version}.toString());
            data.set("overrides", link->unusedOverrides);
            data.set("added", link->unusedAdded);
            data.set("removed", link->unusedRemoved);
            result.set(linkKey, std::move(data));
        }
    }
    Array components;
    for (const Component* component : object.allComponents()) {
        if (component == &object.transform() || component->isDestroyed()) {
            continue;
        }
        MUTT_TRY_ASSIGN(Value item, writeComponent(*component));
        components.push_back(std::move(item));
    }
    result.set("components", std::move(components));
    return result;
}

Result<Value> SceneWriter::writeComponent(const Component& component) const {
    Object item;
    item.set("id", component.fileId().toString());
    if (component.type()) {
        item.set("type", component.type()->name);
    } else {
        item.set("type", static_cast<const UnknownComponent&>(component).name);
    }
    if (!component.enabled()) {
        item.set("enabled", false);
    }
    if (form == Form::State && component.prefabId_) {
        item.set(prefabIdKey, component.prefabId_.toString());
    }
    MUTT_TRY_ASSIGN(Object values, properties(component));
    item.set("properties", std::move(values));
    return Value(std::move(item));
}

Result<Object> SceneWriter::properties(const Component& component) const {
    if (!component.type()) {
        return static_cast<const UnknownComponent&>(component).properties;
    }
    MUTT_TRY_ASSIGN(Object result, collie::writeProperties(*component.type(),
                                                           collie::TypeInfo::pointer(component), this));
    for (const auto& [name, value] : component.unknownProperties_) {
        if (!result.contains(name)) {
            result.set(name, value);
        }
    }
    if (const collie::TypeInfo* type = component.ownProperties()) {
        MUTT_TRY_ASSIGN(Object own, collie::writeProperties(*type, collie::TypeInfo::pointer(component), this));
        for (const auto& [name, value] : component.unusedProperties_) {
            if (!own.contains(name)) {
                own.set(name, value);
            }
        }
        if (!own.empty()) {
            result.set(ownPropertiesKey, std::move(own));
        }
    }
    return result;
}

// --- Prefab instances ---------------------------------------------------------------------------------------------

const SceneWriter::Parts& SceneWriter::partsOf(const GameObject& root) const {
    const auto known = parts.find(&root);
    if (known != parts.end()) {
        return known->second;
    }
    Parts& result = parts[&root];
    const auto add = [&](const auto& self, const GameObject& object) -> void {
        result.emplace(object.prefabId_, &object);
        for (const auto& child : object.children()) {
            // A copy inside the instance has the same ID in the prefab. Only the first one counts.
            if (!child->isDestroyed() && !child->prefab() && child->prefabId_ &&
                child->prefabParent_ == object.prefabId_ && !result.contains(child->prefabId_)) {
                self(self, *child);
            }
        }
    };
    add(add, root);
    return result;
}

const GameObject* SceneWriter::instanceOf(const GameObject& object) const {
    const GameObject* root = &object;
    while (root && !root->prefab() && root != baked) {
        root = root->parent();
    }
    return root == baked ? nullptr : root;
}

const SceneWriter::Names& SceneWriter::namesOf(const PrefabLink& link) const {
    const auto [it, isNew] = names.try_emplace(link.file.get());
    if (isNew && link.file) {
        for (const Value& item : listIn(*link.file, "objects")) {
            const Object& object = *item.asObject();
            if (const Value* path = object.find(pathKey)) {
                it->second.paths.emplace(idIn(object), readPath(*path));
            }
            for (const Value& component : listIn(object, "components")) {
                if (component.asObject()) {
                    it->second.components.emplace(idIn(*component.asObject()), innerIdOf(*component.asObject()));
                }
            }
        }
    }
    return it->second;
}

std::vector<Id64> SceneWriter::pathInPrefab(const GameObject& root, Id64 id) const {
    const Names& known = namesOf(*root.prefab());
    const auto it = known.paths.find(id);
    return it != known.paths.end() ? it->second : std::vector{id};
}

Id64 SceneWriter::innerId(const GameObject& root, Id64 component) const {
    const Names& known = namesOf(*root.prefab());
    const auto it = known.components.find(component);
    return it != known.components.end() ? it->second : component;
}

std::vector<Id64> SceneWriter::pathTo(const GameObject& object) const {
    const GameObject* root = form == Form::File ? instanceOf(object) : nullptr;
    if (!root || root == &object) {
        return {object.fileId()};
    }
    const Parts& known = partsOf(*root);
    const auto it = known.find(object.prefabId_);
    if (it == known.end() || it->second != &object) {
        return {root->fileId(), object.fileId()};
    }
    std::vector<Id64> path = pathInPrefab(*root, object.prefabId_);
    path.insert(path.begin(), root->fileId());
    return path;
}

Id64 SceneWriter::idOf(const Component& component) const {
    const GameObject& object = component.gameObject();
    const GameObject* root = form == Form::File && component.prefabId_ ? instanceOf(object) : nullptr;
    if (!root) {
        return component.fileId();
    }
    const Parts& known = partsOf(*root);
    const auto it = known.find(object.prefabId_);
    if (it == known.end() || it->second != &object) {
        return component.fileId();
    }
    const auto first = std::ranges::find_if(object.components_, [&](const auto& other) {
        return other->prefabId_ == component.prefabId_ && !other->isDestroyed();
    });
    return first != object.components_.end() && first->get() == &component ? innerId(*root, component.prefabId_)
                                                                              : component.fileId();
}

// An object that the prefab does not have, with its descendants.
Result<Value> SceneWriter::writeAdded(const GameObject& object) const {
    MUTT_TRY_ASSIGN(Object result, writeObject(object));
    Array children;
    for (const auto& child : object.children()) {
        if (!child->isDestroyed() && !child->prefab()) {
            MUTT_TRY_ASSIGN(Value written, writeAdded(*child));
            children.push_back(std::move(written));
        }
    }
    if (!children.empty()) {
        result.set("children", std::move(children));
    }
    return Value(std::move(result));
}

Result<void> SceneWriter::writeInstance(const GameObject& root, Array& list) const {
    const PrefabLink& link = *root.prefab();
    const Parts& known = partsOf(root);
    Array overrides;
    Array added;
    Array removed;

    // The same instance without any differences, for comparison.
    Scene plain(scene.world(), "");
    struct Cleanup {
        Scene& scene;
        ~Cleanup() { scene.world().destroyAll(scene); }
    } cleanup{plain};
    SceneWriter plainWriter(plain);
    plainWriter.compared = &known;
    const Parts* original = nullptr;
    if (link.file) {
        MUTT_TRY(SceneReader(plain).buildPlain(link, root.fileId()));
        original = &plainWriter.partsOf(*plain.roots().front());
    }

    const auto compare = [&](const Array& target, const Object& now, const Object& before, const collie::TypeInfo* type,
                             const std::string& prefix, const Id64 component,
                             std::initializer_list<std::string_view> skipped) -> Result<void> {
        const auto isSkipped = [&](std::string_view key) { return std::ranges::find(skipped, key) != skipped.end(); };
        const auto change = [&](const std::string& name, Value value) {
            Object entry;
            entry.set("target", target);
            if (component) {
                entry.set("component", component.toString());
            }
            entry.set("property", prefix + name);
            entry.set("value", std::move(value));
            overrides.emplace_back(std::move(entry));
        };
        for (const auto& [name, value] : now) {
            const Value* old = before.find(name);
            if (!isSkipped(name) && (!old || *old != value)) {
                change(name, value);
            }
        }
        for (const auto& item : before) {
            const collie::Property* property = type ? type->findProperty(item.first) : nullptr;
            if (property && !isSkipped(item.first) && !now.contains(item.first)) {
                MUTT_TRY_ASSIGN(Value value, collie::toValue(property->type, property->defaultValue, this));
                if (value != item.second) {
                    change(item.first, std::move(value));
                }
            }
        }
        return {};
    };

    const auto visit = [&](const auto& self, const GameObject& object, const GameObject* before) -> Result<void> {
        const bool isRoot = &object == &root;
        const Array target = isRoot ? Array() : idList(pathInPrefab(root, object.prefabId_));
        if (before) {
            Object fields;
            Object oldFields;
            for (const auto& [from, to] : {std::pair(&object, &fields), std::pair(before, &oldFields)}) {
                to->set("name", from->name());
                to->set("active", from->active());
                to->set("runWhilePaused", from->runWhilePaused());
                to->set("persistent", from->persistent());
            }
            // The name, position, and rotation of the root always belong to the instance.
            if (isRoot) {
                fields.erase("name");
            }
            MUTT_TRY(compare(target, fields, oldFields, nullptr, "", {}, {}));
            MUTT_TRY_ASSIGN(const Object transform, properties(object.transform()));
            MUTT_TRY_ASSIGN(const Object oldTransform, plainWriter.properties(before->transform()));
            if (isRoot) {
                MUTT_TRY(compare(target, transform, oldTransform, object.transform().type(), "", {},
                                 {"position", "rotation"}));
            } else {
                MUTT_TRY(compare(target, transform, oldTransform, object.transform().type(), "", {}, {}));
            }
        }

        const auto componentIn = [&](const GameObject& owner, Id64 id) -> const Component* {
            const auto it = std::ranges::find_if(owner.components_, [&](const auto& component) {
                return component->prefabId_ == id && !component->isDestroyed();
            });
            return it != owner.components_.end() ? it->get() : nullptr;
        };
        for (const auto& component : object.components_) {
            if (component->isDestroyed()) {
                continue;
            }
            const Component* old = before && component->prefabId_ ? componentIn(*before, component->prefabId_) : nullptr;
            if (!old || componentIn(object, component->prefabId_) != component.get()) {
                MUTT_TRY_ASSIGN(Value written, writeComponent(*component));
                Object entry;
                entry.set("target", target);
                entry.set("component", std::move(written));
                added.emplace_back(std::move(entry));
                continue;
            }
            const Id64 id = innerId(root, component->prefabId_);
            if (component->enabled() != old->enabled()) {
                Object now;
                now.set("enabled", component->enabled());
                MUTT_TRY(compare(target, now, {}, nullptr, "", id, {}));
            }
            MUTT_TRY_ASSIGN(const Object now, properties(*component));
            MUTT_TRY_ASSIGN(const Object then, plainWriter.properties(*old));
            const collie::TypeInfo* own = component->ownProperties();
            if (own) {
                MUTT_TRY(compare(target, now, then, component->type(), "", id, {ownPropertiesKey}));
                MUTT_TRY(compare(target, objectIn(now, ownPropertiesKey), objectIn(then, ownPropertiesKey), own,
                                 std::string(ownPropertiesKey) + ".", id, {}));
            } else {
                MUTT_TRY(compare(target, now, then, component->type(), "", id, {}));
            }
        }
        if (before) {
            for (const auto& component : before->components_) {
                if (component->prefabId_ && !componentIn(object, component->prefabId_)) {
                    Object entry;
                    entry.set("target", target);
                    entry.set("component", innerId(root, component->prefabId_).toString());
                    removed.emplace_back(std::move(entry));
                }
            }
            for (const auto& child : before->children()) {
                if (!known.contains(child->prefabId_)) {
                    Object entry;
                    entry.set("target", idList(pathInPrefab(root, child->prefabId_)));
                    removed.emplace_back(std::move(entry));
                }
            }
        }
        for (const auto& child : object.children()) {
            if (child->isDestroyed() || child->prefab()) {
                continue;
            }
            const auto part = known.find(child->prefabId_);
            const auto old = original ? original->find(child->prefabId_) : Parts::const_iterator();
            if (child->prefabId_ && part != known.end() && part->second == child.get() && original &&
                old != original->end()) {
                MUTT_TRY(self(self, *child, old->second));
                continue;
            }
            MUTT_TRY_ASSIGN(Value written, writeAdded(*child));
            Object entry;
            entry.set("target", target);
            entry.set("object", std::move(written));
            added.emplace_back(std::move(entry));
        }
        return {};
    };
    MUTT_TRY(visit(visit, root, original ? original->at(root.prefabId_) : nullptr));

    const auto append = [](Array& target, const Array& unused) {
        target.insert(target.end(), unused.begin(), unused.end());
    };
    append(overrides, link.unusedOverrides);
    append(added, link.unusedAdded);
    append(removed, link.unusedRemoved);

    Object result;
    result.set("id", root.fileId().toString());
    result.set("name", root.name());
    if (root.parent()) {
        const std::vector<Id64> path = pathTo(*root.parent());
        result.set("parent", path.size() == 1 ? Value(path.front().toString()) : Value(idList(path)));
    }
    MUTT_TRY_ASSIGN(Object transform, properties(root.transform()));
    if (link.file) {
        transform.erase("scale");  // an override, if it differs
    }
    if (!transform.empty()) {
        result.set("transform", std::move(transform));
    }
    MUTT_TRY_ASSIGN(Value asset, collie::toValue({.kind = collie::Kind::Asset},
                                                 collie::Var(collie::AssetPointer(link.asset.slot())), nullptr));
    Object prefab;
    prefab.set("asset", std::move(asset));
    prefab.set("overrides", std::move(overrides));
    prefab.set("added", std::move(added));
    prefab.set("removed", std::move(removed));
    result.set("prefab", std::move(prefab));
    list.emplace_back(std::move(result));

    // Other instances inside this one have entries of their own.
    const auto writeInner = [&](const auto& self, const GameObject& object) -> Result<void> {
        for (const auto& child : object.children()) {
            MUTT_TRY(child->prefab() ? writeTree(*child, list) : self(self, *child));
        }
        return {};
    };
    return writeInner(writeInner, root);
}

// --- References ---------------------------------------------------------------------------------------------------

bool SceneWriter::isKept(const GameObject& object, Id64 component) const {
    if (!compared) {
        return true;
    }
    const auto part = compared->find(object.prefabId_);
    return part != compared->end() && (!component || std::ranges::any_of(part->second->components_, [&](const auto& item) {
        return item->prefabId_ == component && !item->isDestroyed();
    }));
}

std::optional<collie::FileReference> SceneWriter::object(collie::ObjectRef reference) const {
    const GameObject* object = scene.world().find(Handle<GameObject>{reference.index, reference.generation});
    if (!object || object->isDestroyed() || &object->scene() != &scene || !isKept(*object, {})) {
        return std::nullopt;
    }
    return collie::FileReference{pathTo(*object), std::nullopt};
}

std::optional<collie::FileReference> SceneWriter::component(collie::ComponentRef reference) const {
    const Component* component = scene.world().find(Handle<Component>{reference.index, reference.generation});
    if (!component || component->isDestroyed() || &component->gameObject().scene() != &scene ||
        !isKept(component->gameObject(), component->prefabId_)) {
        return std::nullopt;
    }
    collie::FileReference result{pathTo(component->gameObject()), std::nullopt};
    if (component != &component->gameObject().transform()) {
        result.component = idOf(*component);
    }
    return result;
}

Result<std::string> writeScene(const Scene& scene) {
    return SceneWriter(scene).write();
}

}  // namespace mutt::corgi
