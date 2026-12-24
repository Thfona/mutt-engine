#include <algorithm>
#include <format>

#include "mutt/beagle/log.h"
#include "mutt/corgi/world.h"
#include "scene_reader.h"

namespace mutt::corgi {
namespace {

using collie::Array;
using collie::Object;
using collie::Value;

Result<Id64> readId(const Object& object, std::string_view key) {
    const Value* value = object.find(key);
    const std::string* text = value ? value->asString() : nullptr;
    const auto id = text ? Id64::parse(*text) : std::nullopt;
    if (!id || !*id) {
        return Error(ErrorCode::InvalidData, std::format("\"{}\" must be an ID of 16 lowercase hex digits", key));
    }
    return *id;
}

Result<bool> readBool(const Object& object, std::string_view key, bool fallback) {
    const Value* value = object.find(key);
    if (!value) {
        return fallback;
    }
    if (!value->asBool()) {
        return Error(ErrorCode::InvalidData, std::format("\"{}\" must be true or false", key));
    }
    return *value->asBool();
}

// An empty list if the entry is missing.
Result<const Array*> readArray(const Object& object, std::string_view key) {
    static const Array empty;
    const Value* value = object.find(key);
    if (!value) {
        return &empty;
    }
    if (!value->asArray()) {
        return Error(ErrorCode::InvalidData, std::format("\"{}\" must be a list", key));
    }
    return value->asArray();
}

void warnAboutUnknownKeys(const Object& object, std::initializer_list<std::string_view> known, std::string_view where) {
    for (const auto& [key, value] : object) {
        if (std::ranges::find(known, key) == known.end()) {
            MUTT_LOG_WARN("corgi", "{}: unknown entry \"{}\" is ignored", where, key);
        }
    }
}

}  // namespace

// --- Reading ----------------------------------------------------------------------------------------------------

Result<void> SceneReader::read(const Object& file) {
    warnAboutUnknownKeys(file, {"format", "version", "objects"}, scene.path());
    MUTT_TRY_ASSIGN(const Array* list, readArray(file, "objects"));
    for (std::size_t i = 0; i < list->size(); ++i) {
        const Object* object = (*list)[i].asObject();
        if (!object) {
            return Error(ErrorCode::InvalidData, std::format("object {} in the list is not an object", i + 1));
        }
        MUTT_TRY(object->contains("prefab") ? addInstance(*object, i + 1) : addEntry(*object, i + 1));
    }
    MUTT_TRY(build(nullptr));
    for (const auto& root : scene.roots_) {
        root->updateActiveInHierarchy();
    }
    return {};
}

Result<void> SceneReader::addEntry(const Object& object, std::size_t number) {
    Entry entry;
    entry.object = &object;
    if (const Value* name = object.find("name")) {
        if (!name->asString()) {
            return Error(ErrorCode::InvalidData, std::format("the name of object {} must be text", number));
        }
        entry.name = *name->asString();
    }
    auto id = readId(object, "id");
    if (!id) {
        return std::move(id).error().withContext(std::format("object {} (\"{}\")", number, entry.name));
    }
    entry.id = *id;
    if (!indices.emplace(entry.id, entries.size()).second) {
        return Error(ErrorCode::InvalidData, std::format("two objects have the ID {}", entry.id.toString()));
    }
    entries.push_back(std::move(entry));
    return {};
}

Result<void> SceneReader::addInstance(const Object& object, std::size_t number) {
    const auto where = [&] {
        const Value* name = object.find("name");
        return std::format("object {} (\"{}\")", number, name && name->asString() ? *name->asString() : "instance");
    };
    auto id = readId(object, "id");
    if (!id) {
        return std::move(id).error().withContext(where());
    }
    warnAboutUnknownKeys(
        object, {"id", "name", "active", "runWhilePaused", "persistent", "parent", "transform", "prefab"}, where());
    const Object* entry = object.find("prefab")->asObject();
    if (!entry) {
        return Error(ErrorCode::InvalidData, "\"prefab\" must be an object").withContext(where());
    }
    if (auto result = checkInstance(*entry); !result) {
        return std::move(result).error().withContext(where());
    }
    const Value& asset = *entry->find("asset");
    MUTT_TRY_ASSIGN(const collie::AssetReference reference, collie::readAssetReference(asset));
    const auto prefab = scene.world().assets().load<PrefabAsset>(reference, where());

    Expansion expansion;
    if (prefab) {
        auto result = expandPrefab(*prefab->file, entry, *id, where());
        if (!result) {
            return std::move(result).error().withContext(where());
        }
        expansion = std::move(result).value();
    } else {
        // An empty object takes its place, so that the rest of the scene can be used.
        expansion.objects.emplace_back().set("id", id->toString());
        for (const auto& [key, list] : {std::pair("overrides", &expansion.unusedOverrides),
                                        std::pair("added", &expansion.unusedAdded),
                                        std::pair("removed", &expansion.unusedRemoved)}) {
            MUTT_TRY_ASSIGN(const Array* items, readArray(*entry, key));
            *list = *items;
        }
    }

    Object& root = expansion.objects.front();
    for (const std::string_view key : {"name", "active", "runWhilePaused", "persistent", "parent"}) {
        if (const Value* value = object.find(key)) {
            root.set(key, *value);
        }
    }
    if (object.contains("parent") && !object.contains("persistent")) {
        root.erase("persistent");  // what the prefab says is for instances at the top level
    }
    // The position and rotation of the prefab itself do not matter.
    Object transform;
    if (const Value* own = root.find("transform"); own && own->asObject()) {
        if (const Value* scale = own->asObject()->find("scale")) {
            transform.set("scale", *scale);
        }
    }
    if (const Value* given = object.find("transform")) {
        if (!given->asObject()) {
            return Error(ErrorCode::InvalidData, "\"transform\" must be an object").withContext(where());
        }
        for (const auto& [key, value] : *given->asObject()) {
            transform.set(key, value);
        }
    }
    root.set("transform", std::move(transform));
    if (scene.world().isEditMode()) {
        Object link;
        link.set("asset", asset);
        link.set("missing", !prefab);
        link.set("overrides", std::move(expansion.unusedOverrides));
        link.set("added", std::move(expansion.unusedAdded));
        link.set("removed", std::move(expansion.unusedRemoved));
        root.set(linkKey, std::move(link));
    }
    for (Object& item : expansion.objects) {
        MUTT_TRY(addEntry(expanded.emplace_back(std::move(item)), number));
    }
    return {};
}

// An object of an instance is named by a path, like in a reference.
Result<Id64> SceneReader::readParent(const Entry& entry) const {
    const Value& value = *entry.object->find("parent");
    const Array* path = value.asArray();
    if (!path) {
        return readId(*entry.object, "parent");
    }
    std::vector<Id64> ids;
    for (const Value& item : *path) {
        ids.push_back(item.asString() ? Id64::parse(*item.asString()).value_or(Id64{}) : Id64{});
    }
    if (ids.empty() || ids.size() > 2 || std::ranges::find(ids, Id64{}) != ids.end()) {
        return Error(ErrorCode::InvalidData, "\"parent\" must be an ID, or the IDs of an instance and an object in it");
    }
    if (ids.size() == 1) {
        return ids.front();
    }
    const Id64 inside = idInInstance(ids[0], ids[1]);
    return indices.contains(inside) ? inside : ids[1];
}

Result<void> SceneReader::build(GameObject* outer) {
    // Parents may come after their children in the file.
    std::vector<std::size_t> stack;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        Entry& entry = entries[i];
        if (!entry.object->contains("parent")) {
            stack.push_back(i);
            continue;
        }
        auto id = readParent(entry);
        if (!id) {
            return std::move(id).error().withContext(std::format("object \"{}\"", entry.name));
        }
        const auto parent = indices.find(*id);
        if (parent == indices.end()) {
            return Error(ErrorCode::InvalidData, std::format("the parent of \"{}\", {}, is not in the file", entry.name,
                                                             id->toString()));
        }
        entry.parent = parent->second;
        entries[parent->second].children.push_back(i);
    }

    // Created in tree order, which is also the order in which their callbacks run.
    std::ranges::reverse(stack);
    std::size_t done = 0;
    const auto countTree = [&](const auto& self, const Entry& entry) -> std::size_t {
        std::size_t count = 1;
        for (const std::size_t child : entry.children) {
            count += self(self, entries[child]);
        }
        return count;
    };
    while (!stack.empty()) {
        const Entry& entry = entries[stack.back()];
        stack.pop_back();
        if (GameObject* kept = entry.parent || outer ? nullptr : scene.world().findPersistent(entry.id, scene.path())) {
            // It came along from an earlier visit to this scene. Others in the file may refer to it.
            forEachInTree(*kept, [&](GameObject& object) {
                objects.emplace(object.fileId(), &object);
                for (const auto& component : object.components_) {
                    components.emplace(component->fileId(), component.get());
                }
            });
            done += countTree(countTree, entry);
            continue;
        }
        stack.insert(stack.end(), entry.children.rbegin(), entry.children.rend());
        GameObject* parent = entry.parent ? objects.at(entries[*entry.parent].id) : outer;
        if (auto result = createObject(entry, parent); !result) {
            return std::move(result).error().withContext(std::format("object \"{}\"", entry.name));
        }
        ++done;
    }
    if (done != entries.size()) {
        return Error(ErrorCode::InvalidData, "some objects are their own ancestors");
    }
    return readProperties();
}

Result<void> SceneReader::readProperties() {
    // References can point anywhere in the file, so properties are read once everything exists.
    for (const PendingComponent& item : pending) {
        requester = std::format("{} on \"{}\"", item.component->type()->name, item.component->gameObject().name());
        Object values = *item.properties;
        if (item.component->ownProperties()) {
            values.erase(ownPropertiesKey);
        }
        MUTT_TRY(collie::readProperties(*item.component->type(), collie::TypeInfo::pointer(*item.component), values,
                                        this, requester, &item.component->unknownProperties_));
        setOwnProperties(*item.component, *item.properties);
    }
    return {};
}

Result<GameObject*> SceneReader::instantiate(const labrador::AssetRef<PrefabAsset>& prefab,
                                             const InstanceOptions& options) {
    const Id64 id = Id64::random();
    MUTT_TRY_ASSIGN(Expansion expansion, expandPrefab(*prefab->file, nullptr, id, prefab.path()));
    Object& root = expansion.objects.front();
    if (options.name) {
        root.set("name", *options.name);
    }
    if (options.parent) {
        root.erase("persistent");
    }
    if (scene.world().isEditMode()) {
        MUTT_TRY_ASSIGN(Value asset, collie::toValue({.kind = collie::Kind::Asset},
                                                     collie::Var(collie::AssetPointer(prefab.slot())), nullptr));
        Object link;
        link.set("asset", std::move(asset));
        root.set(linkKey, std::move(link));
    }
    for (Object& item : expansion.objects) {
        MUTT_TRY(addEntry(expanded.emplace_back(std::move(item)), expanded.size()));
    }
    auto result = build(options.parent);
    const auto created = objects.find(id);
    if (!result) {
        if (created != objects.end()) {
            created->second->destroy();
        }
        return std::move(result).error();
    }
    GameObject& object = *created->second;
    object.transform().setPosition(options.position);
    object.transform().setRotation(options.rotation);
    object.updateActiveInHierarchy();
    return &object;
}

Result<void> SceneReader::buildPlain(const PrefabLink& link, Id64 instance) {
    plainFile = link.file;
    MUTT_TRY_ASSIGN(Expansion expansion, expandPrefab(*link.file, nullptr, instance, link.asset.path()));
    Object data;
    data.set("asset", Object());
    expansion.objects.front().set(linkKey, std::move(data));
    for (Object& item : expansion.objects) {
        MUTT_TRY(addEntry(expanded.emplace_back(std::move(item)), expanded.size()));
    }
    return build(nullptr);
}

void SceneReader::setLink(GameObject& object, const Object& data) {
    if (!scene.world().isEditMode()) {
        return;
    }
    object.prefabId_ = idIn(data, prefabIdKey);
    object.prefabParent_ = idIn(data, prefabParentKey);
    const Value* value = data.find(linkKey);
    const Object* link = value ? value->asObject() : nullptr;
    if (!link) {
        object.prefab_.reset();
        return;
    }
    object.prefab_ = std::make_unique<PrefabLink>();
    const Value* missing = link->find("missing");
    const Value* asset = link->find("asset");
    const auto reference = asset ? collie::readAssetReference(*asset) : Error(ErrorCode::InvalidData, "");
    if (plainFile) {
        object.prefab_->file = plainFile;
    } else if (reference) {
        auto& versions = scene.world().prefabVersions_;
        const auto prefab = scene.world().assets().load<PrefabAsset>(*reference, object.name());
        object.prefab_->asset = prefab;
        if (!(missing && missing->asBool() && *missing->asBool())) {
            // The version that it was built from, which can be an older one. A scene file always means the current one.
            const auto known = versions.find(idIn(*link, "version").value);
            if (known != versions.end()) {
                object.prefab_->file = known->second;
                object.prefab_->version = known->first;
            } else if (prefab) {
                object.prefab_->file = prefab->file;
                object.prefab_->version = prefab->version;
                versions.emplace(prefab->version, prefab->file);
            }
        }
    }
    const auto listIn = [&](std::string_view key) {
        const Value* list = link->find(key);
        return list && list->asArray() ? *list->asArray() : Array();
    };
    object.prefab_->unusedOverrides = listIn("overrides");
    object.prefab_->unusedAdded = listIn("added");
    object.prefab_->unusedRemoved = listIn("removed");
}

void SceneReader::setOwnProperties(Component& component, const Object& values) {
    // Which ones there are can depend on the other properties, which are set by now.
    const collie::TypeInfo* own = component.ownProperties();
    if (!own) {
        return;
    }
    static const Object none;
    const Value* item = values.find(ownPropertiesKey);
    const Object& given = item && item->asObject() ? *item->asObject() : none;
    if (item && !item->asObject()) {
        MUTT_LOG_WARN("corgi", "{}: \"{}\" must be an object. It is ignored", requester, ownPropertiesKey);
    }
    void* pointer = collie::TypeInfo::pointer(component);
    for (const collie::Property& property : own->properties) {
        const auto useDefault = [&](const Error& error) {
            MUTT_LOG_WARN("corgi", "{}: {}: {}. The default is used", requester, property.name, error.text());
        };
        collie::Var var = property.defaultValue;
        if (const Value* value = given.find(property.name)) {
            if (auto read = collie::fromValue(property.type, *value, this)) {
                var = std::move(read).value();
            } else {
                useDefault(read.error());
            }
        }
        if (const auto result = property.set(pointer, std::move(var)); !result) {
            useDefault(result.error());
            static_cast<void>(property.set(pointer, property.defaultValue));
        }
    }
    component.unusedProperties_ = {};
    for (const auto& [name, value] : given) {
        if (!own->findProperty(name)) {
            component.unusedProperties_.set(name, value);
        }
    }
}

Result<void> SceneReader::createObject(const Entry& entry, GameObject* parent) {
    const Object& data = *entry.object;
    warnAboutUnknownKeys(
        data, {"id", "name", "active", "runWhilePaused", "persistent", "parent", "transform", "components", linkKey,
               prefabIdKey, prefabParentKey},
        std::format("object \"{}\"", entry.name));
    GameObject* object = scene.createObject(entry.name, parent);
    object->fileId_ = entry.id;
    objects.emplace(entry.id, object);
    MUTT_TRY_ASSIGN(object->active_, readBool(data, "active", true));
    MUTT_TRY_ASSIGN(object->runWhilePaused_, readBool(data, "runWhilePaused", false));
    MUTT_TRY_ASSIGN(const bool persistent, readBool(data, "persistent", false));
    if (persistent) {
        MUTT_TRY(object->setPersistent(true));
    }
    setLink(*object, data);
    if (const Value* transform = data.find("transform")) {
        if (!transform->asObject()) {
            return Error(ErrorCode::InvalidData, "\"transform\" must be an object");
        }
        pending.push_back({&object->transform(), transform->asObject()});
    }
    MUTT_TRY_ASSIGN(const Array* list, readArray(data, "components"));
    for (std::size_t i = 0; i < list->size(); ++i) {
        if (auto result = createComponent(*object, (*list)[i]); !result) {
            return std::move(result).error().withContext(std::format("component {}", i + 1));
        }
    }
    return {};
}

Result<void> SceneReader::createComponent(GameObject& object, const Value& value) {
    static const Object noProperties;
    const Object* data = value.asObject();
    const Value* typeName = data ? data->find("type") : nullptr;
    if (!typeName || !typeName->asString()) {
        return Error(ErrorCode::InvalidData, "a component needs an \"id\" and a \"type\"");
    }
    const std::string& name = *typeName->asString();
    warnAboutUnknownKeys(*data, {"id", "type", "enabled", "properties", prefabIdKey},
                         std::format("{} on \"{}\"", name, object.name()));
    MUTT_TRY_ASSIGN(const Id64 id, readId(*data, "id"));
    MUTT_TRY_ASSIGN(const bool enabled, readBool(*data, "enabled", true));
    const Object* properties = &noProperties;
    if (const Value* item = data->find("properties")) {
        properties = item->asObject();
        if (!properties) {
            return Error(ErrorCode::InvalidData, "\"properties\" must be an object");
        }
    }

    Component* component = nullptr;
    const collie::TypeInfo* type = scene.world().registry().findByName(name);
    if (type) {
        // What it needs may come later in the file. The world adds what is missing in the end.
        MUTT_TRY_ASSIGN(component, object.createComponent(*type));
        pending.push_back({component, properties});
    } else {
        MUTT_LOG_WARN("corgi", "\"{}\" has a component of the unknown type {}. It does nothing, and is kept in the file",
                      object.name(), name);
        auto unknown = std::make_unique<UnknownComponent>();
        unknown->name = name;
        unknown->properties = *properties;
        component = unknown.get();
        object.attach(std::move(unknown), nullptr);
    }
    component->fileId_ = id;
    component->enabled_ = enabled;
    if (scene.world().isEditMode() && data->contains(prefabIdKey)) {
        MUTT_TRY_ASSIGN(component->prefabId_, readId(*data, prefabIdKey));
    }
    if (!components.emplace(id, component).second) {
        return Error(ErrorCode::InvalidData, std::format("two components have the ID {}", id.toString()));
    }
    return {};
}

Result<collie::Var> SceneReader::object(const collie::FileReference& reference) {
    auto it = reference.path.size() == 1 ? objects.find(reference.path.front()) : objects.end();
    if (reference.path.size() == 2) {
        // Inside an instance: an object of the prefab, or one that was added.
        it = objects.find(idInInstance(reference.path[0], reference.path[1]));
        it = it == objects.end() ? objects.find(reference.path[1]) : it;
    }
    if (it == objects.end()) {
        return Error(ErrorCode::NotFound, std::format("{} refers to an object that is not in the file ({})", requester,
                                                      reference.path.back().toString()));
    }
    const auto handle = it->second->handle();
    return collie::Var(collie::ObjectRef{handle.index, handle.generation});
}

Result<collie::Var> SceneReader::component(const collie::FileReference& reference) {
    MUTT_TRY_ASSIGN(const collie::Var target, object(reference));
    const auto& handle = *target.get<collie::ObjectRef>();
    const GameObject* owner = scene.world().find(Handle<GameObject>{handle.index, handle.generation});
    // A Transform has no ID of its own in the file, so a reference to it names only the object.
    const Component* found = &owner->transform();
    if (reference.component) {
        auto it = components.find(*reference.component);
        if (it == components.end()) {
            it = components.find(idInInstance(reference.path.front(), *reference.component));
        }
        found = it != components.end() && &it->second->gameObject() == owner ? it->second : nullptr;
    }
    if (!found) {
        return Error(ErrorCode::NotFound, std::format("{} refers to a component that \"{}\" does not have ({})",
                                                      requester, owner->name(), reference.component->toString()));
    }
    return collie::Var(collie::ComponentRef{found->handle().index, found->handle().generation});
}

Result<collie::Var> SceneReader::asset(const collie::AssetReference& reference, const std::string& assetType) {
    return collie::Var(collie::AssetPointer(scene.world().assets().loadUntyped(reference, assetType, requester)));
}

}  // namespace mutt::corgi
