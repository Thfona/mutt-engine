#include "prefab_file.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <format>
#include <unordered_map>

#include "mutt/beagle/log.h"
#include "mutt/collie/serialize.h"

namespace mutt::corgi {
namespace {

using collie::Array;
using collie::Object;
using collie::Value;

constexpr std::string_view transformFields[] = {"position", "rotation", "scale"};
constexpr std::string_view objectFields[] = {"name", "active", "runWhilePaused", "persistent"};

Error invalid(std::string text) { return {ErrorCode::InvalidData, std::move(text)}; }

Result<void> checkList(const Object& object, std::string_view key) {
    const Value* value = object.find(key);
    return value && !value->asArray() ? Result<void>(invalid(std::format("\"{}\" must be a list", key)))
                                      : Result<void>();
}

// The IDs in "target", which lead from the instance to an object. Empty for the root.
Result<std::vector<Id64>> readTarget(const Object& entry) {
    MUTT_TRY(checkList(entry, "target"));
    std::vector<Id64> path;
    for (const Value& item : listIn(entry, "target")) {
        const auto id = item.asString() ? Id64::parse(*item.asString()) : std::nullopt;
        if (!id) {
            return invalid("a \"target\" must be a list of IDs");
        }
        path.push_back(*id);
    }
    return path;
}

// References in the file of a prefab point to objects of the same instance.
void localize(Value& value, Id64 instance, Id64 root) {
    if (Array* list = value.asArray()) {
        for (Value& item : *list) {
            localize(item, instance, root);
        }
        return;
    }
    Object* object = value.asObject();
    if (!object) {
        return;
    }
    if (!object->contains("$object")) {
        for (auto& [key, item] : *object) {
            localize(item, instance, root);
        }
        return;
    }
    if (const Id64 id = idIn(*object, "$object")) {
        object->set("$object", (id == root ? instance : idInInstance(instance, id)).toString());
        if (const Id64 component = idIn(*object, "component")) {
            object->set("component", idInInstance(instance, component).toString());
        }
    }
}

Object& childObject(Object& object, std::string_view key) {
    Value* value = object.find(key);
    if (!value || !value->asObject()) {
        value = &object.set(key, Object());
    }
    return *value->asObject();
}

class Expander {
public:
    Expander(Id64 instance, std::string_view where) : instance_(instance), where_(where) {}

    void copy(const Object& file) {
        root_ = idIn(*findPrefabRoot(file));
        const Array& list = listIn(file, "objects");
        // The root comes first in the result.
        const auto add = [&](const Value& item) {
            Object object = *item.asObject();
            const Id64 id = idIn(object);
            const Id64 parent = idIn(object, "parent");
            byId_.emplace(id, result.objects.size());
            object.set("id", (id == root_ ? instance_ : idInInstance(instance_, id)).toString());
            object.set(prefabIdKey, id.toString());
            if (parent) {
                object.set("parent", (parent == root_ ? instance_ : idInInstance(instance_, parent)).toString());
                object.set(prefabParentKey, parent.toString());
            }
            Value* components = object.find("components");
            for (Value& component : components && components->asArray() ? *components->asArray() : none_) {
                Object* data = component.asObject();
                const Id64 inPrefab = data ? idIn(*data) : Id64{};
                if (inPrefab) {
                    data->set("id", idInInstance(instance_, inPrefab).toString());
                    data->set(prefabIdKey, inPrefab.toString());
                    if (Value* properties = data->find("properties")) {
                        localize(*properties, instance_, root_);
                    }
                }
            }
            result.objects.push_back(std::move(object));
        };
        for (const bool wantRoot : {true, false}) {
            for (const Value& item : list) {
                if ((idIn(*item.asObject()) == root_) == wantRoot) {
                    add(item);
                }
            }
        }
        gone_.resize(result.objects.size());
    }

    Result<void> apply(const Object& entry) {
        for (const std::string_view key : {"overrides", "added", "removed"}) {
            MUTT_TRY(checkList(entry, key));
        }
        for (const Value& item : listIn(entry, "removed")) {
            MUTT_TRY(remove(item));
        }
        for (const Value& item : listIn(entry, "overrides")) {
            MUTT_TRY(change(item));
        }
        for (const Value& item : listIn(entry, "added")) {
            MUTT_TRY(add(item));
        }
        std::size_t index = 0;
        std::erase_if(result.objects, [&](const Object&) { return index < gone_.size() && gone_[index++]; });
        return {};
    }

    Expansion result;

private:
    // nullptr if the prefab does not have it any more.
    Object* find(const std::vector<Id64>& target) {
        if (target.size() > 1) {
            return nullptr;  // inside a nested prefab
        }
        const auto it = byId_.find(target.empty() ? root_ : target.front());
        return it != byId_.end() && !gone_[it->second] ? &result.objects[it->second] : nullptr;
    }
    Object* findComponent(Object& object, Id64 inPrefab) {
        Value* components = object.find("components");
        for (Value& item : components && components->asArray() ? *components->asArray() : none_) {
            if (Object* data = item.asObject(); data && idIn(*data, prefabIdKey) == inPrefab) {
                return data;
            }
        }
        return nullptr;
    }
    void unused(const Value& item, Array& list, std::string_view kind) {
        MUTT_LOG_WARN("corgi", "{}: {} refers to something that the prefab no longer has. It is ignored, and stays in the file",
                      where_, kind);
        list.push_back(item);
    }

    Result<void> remove(const Value& item) {
        const Object* entry = item.asObject();
        if (!entry) {
            return invalid("an entry of \"removed\" must be an object");
        }
        MUTT_TRY_ASSIGN(const std::vector<Id64> target, readTarget(*entry));
        const bool isComponent = entry->contains("component");
        const Id64 component = idIn(*entry, "component");
        if (isComponent && !component) {
            return invalid("the \"component\" of an entry of \"removed\" must be an ID");
        }
        if (!isComponent && target.empty()) {
            return invalid("the root of an instance cannot be removed");
        }
        Object* object = find(target);
        if (!object || (isComponent && !findComponent(*object, component))) {
            unused(item, result.unusedRemoved, "a removal");
            return {};
        }
        if (isComponent) {
            std::erase_if(*object->find("components")->asArray(), [&](const Value& value) {
                return value.asObject() && idIn(*value.asObject(), prefabIdKey) == component;
            });
            return {};
        }
        // With everything below it. Parents can come after their children in the file.
        gone_[byId_.at(target.front())] = true;
        for (bool changed = true; changed;) {
            changed = false;
            for (std::size_t i = 0; i < result.objects.size(); ++i) {
                const Id64 parent = idIn(result.objects[i], prefabParentKey);
                const auto it = parent ? byId_.find(parent) : byId_.end();
                if (!gone_[i] && it != byId_.end() && gone_[it->second]) {
                    gone_[i] = changed = true;
                }
            }
        }
        return {};
    }

    Result<void> change(const Value& item) {
        const Object* entry = item.asObject();
        const Value* property = entry ? entry->find("property") : nullptr;
        const Value* value = entry ? entry->find("value") : nullptr;
        if (!property || !property->asString() || !value) {
            return invalid("an override needs a \"property\" and a \"value\"");
        }
        MUTT_TRY_ASSIGN(const std::vector<Id64> target, readTarget(*entry));
        const bool isComponent = entry->contains("component");
        const Id64 id = idIn(*entry, "component");
        if (isComponent && !id) {
            return invalid("the \"component\" of an override must be an ID");
        }
        const std::string_view name = *property->asString();
        Object* object = find(target);
        Object* component = object && isComponent ? findComponent(*object, id) : nullptr;
        if (!object || (isComponent && !component)) {
            unused(item, result.unusedOverrides, "an override");
            return {};
        }
        if (component) {
            setProperty(*component, true, name, *value);
        } else if (std::ranges::find(transformFields, name) != std::end(transformFields) ||
                   std::ranges::find(objectFields, name) != std::end(objectFields)) {
            setProperty(*object, false, name, *value);
        } else {
            return invalid(std::format("an object has no property \"{}\"", name));
        }
        return {};
    }

    Result<void> add(const Value& item) {
        const Object* entry = item.asObject();
        const Value* component = entry ? entry->find("component") : nullptr;
        const Value* object = entry ? entry->find("object") : nullptr;
        const Value* content = component ? component : object;
        if (!content || !content->asObject() || (component && object)) {
            return invalid("an entry of \"added\" needs a \"component\" or an \"object\"");
        }
        MUTT_TRY_ASSIGN(const std::vector<Id64> target, readTarget(*entry));
        Object* owner = find(target);
        if (!owner) {
            unused(item, result.unusedAdded, "an addition");
            return {};
        }
        if (component) {
            Value* list = owner->find("components");
            if (!list || !list->asArray()) {
                list = &owner->set("components", Array());
            }
            list->asArray()->push_back(*component);
            return {};
        }
        return addObject(*object->asObject(), *owner->find("id")->asString());
    }

    Result<void> addObject(Object object, const std::string& parent) {
        if (object.contains("prefab")) {
            return invalid("an added object cannot be a prefab instance");
        }
        const Id64 id = idIn(object);
        if (!id) {
            return invalid("an added object needs an \"id\" of 16 lowercase hex digits");
        }
        MUTT_TRY(checkList(object, "children"));
        const Array children = listIn(object, "children");
        object.erase("children");
        object.set("parent", parent);
        result.objects.push_back(std::move(object));
        for (const Value& child : children) {
            if (!child.asObject()) {
                return invalid("the \"children\" of an added object must be objects");
            }
            MUTT_TRY(addObject(*child.asObject(), id.toString()));
        }
        return {};
    }

    Id64 instance_;
    std::string_view where_;
    Id64 root_;
    std::unordered_map<Id64, std::size_t> byId_;
    std::vector<char> gone_;
    Array none_;
};

// The number that undoes a multiplication by an odd number.
constexpr std::uint64_t inverseOf(std::uint64_t factor) {
    std::uint64_t inverse = factor;
    for (int i = 0; i < 6; ++i) {
        inverse *= 2 - factor * inverse;
    }
    return inverse;
}

constexpr std::uint64_t undoShift(std::uint64_t x, int shift) {
    std::uint64_t result = x;
    for (int known = shift; known < 64; known += shift) {
        result = x ^ (result >> shift);
    }
    return result;
}

constexpr std::uint64_t firstFactor = 0x9E3779B97F4A7C15ull;
constexpr std::uint64_t secondFactor = 0xBF58476D1CE4E5B9ull;
constexpr std::uint64_t thirdFactor = 0x94D049BB133111EBull;

}  // namespace

Id64 idIn(const Object& object, std::string_view key) {
    const Value* value = object.find(key);
    const std::string* text = value ? value->asString() : nullptr;
    return text ? Id64::parse(*text).value_or(Id64{}) : Id64{};
}

const Array& listIn(const Object& object, std::string_view key) {
    static const Array empty;
    const Value* value = object.find(key);
    return value && value->asArray() ? *value->asArray() : empty;
}

void setProperty(Object& owner, bool isComponent, std::string_view name, const Value& value) {
    constexpr std::string_view own = "properties.";
    if (!isComponent) {
        const bool inTransform = std::ranges::find(transformFields, name) != std::end(transformFields);
        (inTransform ? childObject(owner, "transform") : owner).set(name, value);
    } else if (name == "enabled") {
        owner.set("enabled", value);
    } else if (name.starts_with(own)) {
        childObject(childObject(owner, "properties"), "properties").set(name.substr(own.size()), value);
    } else {
        childObject(owner, "properties").set(name, value);
    }
}

Id64 idInPrefab(Id64 instance, Id64 inInstance) {
    std::uint64_t x = undoShift(inInstance.value, 31);
    x = undoShift(x * inverseOf(thirdFactor), 27);
    x = undoShift(x * inverseOf(secondFactor), 30);
    return Id64{std::rotr((x ^ instance.value) * inverseOf(firstFactor), 31)};
}

Id64 idInInstance(Id64 instance, Id64 inPrefab) {
    // Mixes the bits well, so that two instances do not share an ID.
    std::uint64_t x = instance.value ^ (std::rotl(inPrefab.value, 31) * firstFactor);
    x = (x ^ (x >> 30)) * secondFactor;
    x = (x ^ (x >> 27)) * thirdFactor;
    x ^= x >> 31;
    return Id64{x == 0 ? 1 : x};
}

const Object* findPrefabRoot(const Object& file) {
    for (const Value& item : listIn(file, "objects")) {
        if (item.asObject() && !item.asObject()->contains("parent")) {
            return item.asObject();
        }
    }
    return nullptr;
}

Result<std::uint64_t> versionOf(const Object& file) {
    MUTT_TRY_ASSIGN(const std::string text, collie::write(file));
    std::uint64_t hash = 0xCBF29CE484222325ull;
    for (const char c : text) {
        hash = (hash ^ static_cast<unsigned char>(c)) * 0x100000001B3ull;
    }
    return hash == 0 ? 1 : hash;
}

Result<void> checkPrefabFile(const Object& file) {
    MUTT_TRY(checkList(file, "objects"));
    int roots = 0;
    std::unordered_map<Id64, int> ids;
    for (const Value& item : listIn(file, "objects")) {
        const Object* object = item.asObject();
        if (!object || !idIn(*object)) {
            return invalid("every object of a prefab needs an \"id\" of 16 lowercase hex digits");
        }
        if (object->contains("prefab")) {
            return Error(ErrorCode::Unsupported,
                         "it contains another prefab, which this version of the engine does not support");
        }
        if (++ids[idIn(*object)] > 1) {
            return invalid(std::format("two objects have the ID {}", idIn(*object).toString()));
        }
        roots += object->contains("parent") ? 0 : 1;
    }
    if (roots != 1) {
        return invalid(std::format("a prefab must have one object without a parent, but this one has {}", roots));
    }
    return {};
}

Result<void> checkInstance(const Object& entry) {
    const Value* asset = entry.find("asset");
    if (!asset) {
        return invalid("a prefab instance has no \"asset\"");
    }
    MUTT_TRY(collie::readAssetReference(*asset));
    for (const std::string_view key : {"overrides", "added", "removed"}) {
        MUTT_TRY(checkList(entry, key));
    }
    return {};
}

Result<Expansion> expandPrefab(const Object& file, const Object* entry, Id64 instance, std::string_view where) {
    Expander expander(instance, where);
    expander.copy(file);
    if (entry) {
        MUTT_TRY(expander.apply(*entry));
    }
    return std::move(expander.result);
}

}  // namespace mutt::corgi
