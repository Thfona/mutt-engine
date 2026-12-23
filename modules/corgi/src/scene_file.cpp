#include <algorithm>
#include <format>

#include "mutt/beagle/log.h"
#include "mutt/corgi/world.h"
#include "scene_reader.h"
#include "scene_writer.h"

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

// Checks a prefab instance although it cannot be created yet, so that a mistake is found when it is made.
Result<void> checkPrefab(const Value& value) {
    const Object* prefab = value.asObject();
    if (!prefab) {
        return Error(ErrorCode::InvalidData, "\"prefab\" must be an object");
    }
    const Value* asset = prefab->find("asset");
    if (!asset) {
        return Error(ErrorCode::InvalidData, "a prefab instance has no \"asset\"");
    }
    MUTT_TRY(collie::readAssetReference(*asset));
    MUTT_TRY_ASSIGN(const Array* overrides, readArray(*prefab, "overrides"));
    for (const Value& item : *overrides) {
        const Object* fields = item.asObject();
        const Value* property = fields ? fields->find("property") : nullptr;
        if (!property || !property->asString() || !fields->contains("value")) {
            return Error(ErrorCode::InvalidData, "an override needs a \"property\" and a \"value\"");
        }
        MUTT_TRY_ASSIGN(const Array* target, readArray(*fields, "target"));
        for (const Value& id : *target) {
            if (!id.asString() || !Id64::parse(*id.asString())) {
                return Error(ErrorCode::InvalidData, "the \"target\" of an override must be a list of IDs");
            }
        }
        if (fields->contains("component")) {
            MUTT_TRY(readId(*fields, "component"));
        }
    }
    MUTT_TRY_ASSIGN(const Array* added, readArray(*prefab, "added"));
    MUTT_TRY_ASSIGN(const Array* removed, readArray(*prefab, "removed"));
    if (!added->empty() || !removed->empty()) {
        return Error(ErrorCode::Unsupported, "\"added\" and \"removed\" must be empty in this version of the engine");
    }
    return Error(ErrorCode::Unsupported, "prefabs are not supported by this version of the engine");
}

}  // namespace

// --- Reading ----------------------------------------------------------------------------------------------------

Result<void> SceneReader::read(const Object& file) {
    warnAboutUnknownKeys(file, {"format", "version", "objects"}, scene.path());
    MUTT_TRY_ASSIGN(const Array* list, readArray(file, "objects"));

    std::vector<Entry> entries;
    std::unordered_map<Id64, std::size_t> indices;
    for (std::size_t i = 0; i < list->size(); ++i) {
        Entry entry;
        entry.object = (*list)[i].asObject();
        if (!entry.object) {
            return Error(ErrorCode::InvalidData, std::format("object {} in the list is not an object", i + 1));
        }
        if (const Value* name = entry.object->find("name")) {
            if (!name->asString()) {
                return Error(ErrorCode::InvalidData, std::format("the name of object {} must be text", i + 1));
            }
            entry.name = *name->asString();
        }
        auto id = readId(*entry.object, "id");
        if (!id) {
            return std::move(id).error().withContext(std::format("object {} (\"{}\")", i + 1, entry.name));
        }
        entry.id = *id;
        if (!indices.emplace(entry.id, i).second) {
            return Error(ErrorCode::InvalidData, std::format("two objects have the ID {}", entry.id.toString()));
        }
        entries.push_back(std::move(entry));
    }

    // Parents may come after their children in the file.
    std::vector<std::size_t> stack;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        Entry& entry = entries[i];
        if (!entry.object->contains("parent")) {
            stack.push_back(i);
            continue;
        }
        auto id = readId(*entry.object, "parent");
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
    std::size_t created = 0;
    while (!stack.empty()) {
        const Entry& entry = entries[stack.back()];
        stack.pop_back();
        stack.insert(stack.end(), entry.children.rbegin(), entry.children.rend());
        GameObject* parent = entry.parent ? objects.at(entries[*entry.parent].id) : nullptr;
        if (auto result = createObject(entry, parent); !result) {
            return std::move(result).error().withContext(std::format("object \"{}\"", entry.name));
        }
        ++created;
    }
    if (created != entries.size()) {
        return Error(ErrorCode::InvalidData, "some objects are their own ancestors");
    }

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
    for (const auto& root : scene.roots_) {
        root->updateActiveInHierarchy();
    }
    return {};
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
        data, {"id", "name", "active", "runWhilePaused", "parent", "transform", "components", "prefab"},
        std::format("object \"{}\"", entry.name));
    if (const Value* prefab = data.find("prefab")) {
        return checkPrefab(*prefab);
    }
    GameObject* object = scene.createObject(entry.name, parent);
    object->fileId_ = entry.id;
    objects.emplace(entry.id, object);
    MUTT_TRY_ASSIGN(object->active_, readBool(data, "active", true));
    MUTT_TRY_ASSIGN(object->runWhilePaused_, readBool(data, "runWhilePaused", false));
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
    warnAboutUnknownKeys(*data, {"id", "type", "enabled", "properties"},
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
    if (!components.emplace(id, component).second) {
        return Error(ErrorCode::InvalidData, std::format("two components have the ID {}", id.toString()));
    }
    return {};
}

Result<collie::Var> SceneReader::object(const collie::FileReference& reference) {
    const auto it = reference.path.size() == 1 ? objects.find(reference.path.front()) : objects.end();
    if (it == objects.end()) {
        return Error(ErrorCode::NotFound, std::format("{} refers to an object that is not in the file ({})", requester,
                                                      reference.path.back().toString()));
    }
    const auto handle = it->second->handle();
    return collie::Var(collie::ObjectRef{handle.index, handle.generation});
}

Result<collie::Var> SceneReader::component(const collie::FileReference& reference) {
    MUTT_TRY_ASSIGN(const collie::Var target, object(reference));
    const GameObject* owner = objects.at(reference.path.front());
    // A Transform has no ID of its own in the file, so a reference to it names only the object.
    const Component* found = &owner->transform();
    if (reference.component) {
        const auto it = components.find(*reference.component);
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

// --- Writing ----------------------------------------------------------------------------------------------------

Result<std::string> SceneWriter::write() const {
    Array list;
    for (const auto& root : scene.roots()) {
        MUTT_TRY(writeTree(*root, list));
    }
    Object file = collie::makeFile("mutt.scene", sceneVersion);
    file.set("objects", std::move(list));
    return collie::write(std::move(file));
}

Result<void> SceneWriter::writeTree(const GameObject& object, Array& list) const {
    if (object.isDestroyed()) {
        return {};
    }
    auto written = writeObject(object);
    if (!written) {
        return std::move(written).error().withContext(std::format("object \"{}\"", object.name()));
    }
    list.push_back(std::move(written).value());
    for (const auto& child : object.children()) {
        MUTT_TRY(writeTree(*child, list));
    }
    return {};
}

Result<Value> SceneWriter::writeObject(const GameObject& object) const {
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
    if (object.parent()) {
        result.set("parent", object.parent()->fileId().toString());
    }
    MUTT_TRY_ASSIGN(Object transform, properties(object.transform()));
    if (!transform.empty()) {
        result.set("transform", std::move(transform));
    }
    Array components;
    for (const Component* component : object.allComponents()) {
        if (component == &object.transform() || component->isDestroyed()) {
            continue;
        }
        Object item;
        item.set("id", component->fileId().toString());
        if (component->type()) {
            item.set("type", component->type()->name);
        } else {
            item.set("type", static_cast<const UnknownComponent*>(component)->name);
        }
        if (!component->enabled()) {
            item.set("enabled", false);
        }
        MUTT_TRY_ASSIGN(Object values, properties(*component));
        item.set("properties", std::move(values));
        components.emplace_back(std::move(item));
    }
    result.set("components", std::move(components));
    return Value(std::move(result));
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

std::optional<collie::FileReference> SceneWriter::object(collie::ObjectRef reference) const {
    const GameObject* object = scene.world().find(Handle<GameObject>{reference.index, reference.generation});
    if (!object || object->isDestroyed() || &object->scene() != &scene) {
        return std::nullopt;
    }
    return collie::FileReference{{object->fileId()}, std::nullopt};
}

std::optional<collie::FileReference> SceneWriter::component(collie::ComponentRef reference) const {
    const Component* component = scene.world().find(Handle<Component>{reference.index, reference.generation});
    if (!component || component->isDestroyed() || &component->gameObject().scene() != &scene) {
        return std::nullopt;
    }
    collie::FileReference result{{component->gameObject().fileId()}, std::nullopt};
    if (component != &component->gameObject().transform()) {
        result.component = component->fileId();
    }
    return result;
}

Result<std::string> writeScene(const Scene& scene) {
    return SceneWriter(scene).write();
}

}  // namespace mutt::corgi
