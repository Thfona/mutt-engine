#include "mutt/shepherd/object_commands.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <unordered_map>
#include <unordered_set>

#include "mutt/boxer/ground.h"
#include "mutt/corgi/prefab.h"
#include "mutt/corgi/prefab_edit.h"
#include "mutt/dalmatian/rendering_service.h"
#include "mutt/papillon/layout.h"
#include "mutt/shepherd/asset_commands.h"
#include "mutt/shepherd/selection.h"

namespace mutt::shepherd {
namespace {

using collie::Array;
using collie::Object;
using collie::Value;
using corgi::GameObject;

constexpr int clipboardVersion = 1;
constexpr const char* clipboardFormat = "mutt.clipboard";

std::span<const std::unique_ptr<GameObject>> childrenOf(const Document& document, const GameObject* parent) {
    return parent ? parent->children() : document.scene().roots();
}

std::size_t indexOf(const Document& document, const GameObject& object) {
    const auto siblings = childrenOf(document, object.parent());
    return static_cast<std::size_t>(
        std::ranges::find(siblings, &object, [](const auto& sibling) { return sibling.get(); }) - siblings.begin());
}

std::string describe(const Document& document, std::string_view verb, std::span<const Id64> ids) {
    const GameObject* only = ids.size() == 1 ? document.find(ids.front()) : nullptr;
    return only ? std::format("{} {}", verb, only->name()) : std::format("{} {} Objects", verb, ids.size());
}

// Everything in a prefab is under its root.
Id64 parentFor(const Document& document, Id64 parent) {
    const auto roots = document.scene().roots();
    return !parent && document.isPrefab() && !roots.empty() ? roots.front()->fileId() : parent;
}

Result<Id64> idOf(const Object& object, std::string_view key) {
    const Value* value = object.find(key);
    const auto id = value && value->asString() ? Id64::parse(*value->asString()) : std::nullopt;
    if (!id || !*id) {
        return Error(ErrorCode::InvalidData, std::format("the copied data has no valid \"{}\"", key));
    }
    return *id;
}

// Gives copies their own identity.
class Remapper {
public:
    explicit Remapper(const Document& document) : document_(document) {}

    // The wish is taken if it is still free.
    Result<Id64> add(Id64 old, Id64 wish = {}) {
        const Id64 fresh = wish && taken_.insert(wish).second ? wish : Id64::random();
        if (!ids_.emplace(old, fresh).second) {
            return Error(ErrorCode::InvalidData, "the copied data uses an ID twice");
        }
        return fresh;
    }
    // Empty for an ID outside the group.
    Id64 find(Id64 old) const {
        const auto it = ids_.find(old);
        return it != ids_.end() ? it->second : Id64{};
    }

    // Works on plain data, so that references in components of unknown types are handled as well.
    void references(Value& value) const {
        if (Array* list = value.asArray()) {
            for (Value& item : *list) {
                references(item);
            }
            return;
        }
        Object* object = value.asObject();
        if (!object) {
            return;
        }
        const Value* target = object->find("$object");
        if (!target) {
            for (auto& [key, item] : *object) {
                references(item);
            }
            return;
        }
        const auto old = target->asString() ? Id64::parse(*target->asString()) : std::nullopt;
        if (!old) {
            return;
        }
        if (const Id64 fresh = find(*old)) {
            object->set("$object", fresh.toString());
            if (const Value* component = object->find("component"); component && component->asString()) {
                const auto oldComponent = Id64::parse(*component->asString());
                if (const Id64 freshComponent = oldComponent ? find(*oldComponent) : Id64{}) {
                    object->set("component", freshComponent.toString());
                }
            }
        } else if (!document_.find(*old)) {
            value = Value();
        }
    }

private:
    const Document& document_;
    std::unordered_map<Id64, Id64> ids_;
    std::unordered_set<Id64> taken_;
};

}  // namespace

Result<Id64> createObject(Document& document, std::string name, Id64 parentId, Vec2 position,
                          std::span<const std::string_view> components) {
    parentId = parentFor(document, parentId);
    CommandScope edit(document, "Create " + name);
    ObjectEdit object = edit.createObject(std::move(name), parentId);
    const GameObject* parent = parentId ? document.find(parentId) : nullptr;
    object.set("transform.position", parent ? parent->transform().toLocal(position) : position);
    for (const std::string_view component : components) {
        object.addComponent(component);
    }
    MUTT_TRY(edit.commit());
    return object.id();
}

namespace {

// How assets are shown in a scene.
struct PlacedKind {
    std::string_view assetType;
    std::string_view components[2];
    std::string_view property;
};
constexpr PlacedKind placedKinds[] = {{"Texture", {"SpriteRenderer"}, "SpriteRenderer.sprite"},
                                      {"AnimationClip", {"SpriteRenderer", "Animator"}, "Animator.clip"},
                                      {"Tileset", {"Tilemap"}, "Tilemap.tileset"}};

}  // namespace

bool canBePlaced(const Document& document, const std::string& path) {
    const std::string type = document.engine().assets().typeOf(path);
    return type == corgi::PrefabAsset::assetTypeName ||
           std::ranges::find(placedKinds, type, &PlacedKind::assetType) != std::end(placedKinds);
}

Result<std::vector<Id64>> placeAssets(Document& document, std::span<const std::string> paths, Vec2 position,
                                      Id64 parentId) {
    labrador::AssetManager& assets = document.engine().assets();
    parentId = parentFor(document, parentId);
    if (const GameObject* parent = document.find(parentId)) {
        position = parent->transform().toLocal(position);
    }
    std::vector<Id64> created;
    CommandScope edit(document, paths.size() == 1 ? "Add " + nameOf(paths.front()) : "Add Assets");
    for (const std::string& path : paths) {
        const std::string type = assets.typeOf(path);
        if (type == corgi::PrefabAsset::assetTypeName) {
            created.push_back(edit.createInstance(path, parentId, position));
            continue;
        }
        const auto kind = std::ranges::find(placedKinds, type, &PlacedKind::assetType);
        if (kind == std::end(placedKinds)) {
            continue;
        }
        const std::string name = nameOf(path);
        ObjectEdit object = edit.createObject(name.substr(0, name.rfind('.')), parentId);
        object.set("transform.position", position);
        for (const std::string_view component : kind->components) {
            // The second may have come with the first.
            const collie::TypeInfo* info = document.world().registry().findByName(component);
            if (info && !document.find(object.id())->getComponent(*info)) {
                object.addComponent(component);
            }
        }
        object.set(kind->property, collie::AssetPointer(assets.loadUntyped({{}, path}, type, "the editor")));
        created.push_back(object.id());
    }
    MUTT_TRY(edit.commit());
    return created;
}

Result<std::vector<std::string>> dropToGround(Document& document, std::span<const Id64> ids) {
    Engine& engine = document.engine();
    MUTT_TRY_ASSIGN(const boxer::PhysicsSettings settings,
                    boxer::readPhysicsSettings(engine.registry(), engine.project().section("physics")));
    const std::vector<Id64> top = topmost(document, ids);
    std::vector<Handle<GameObject>> selected;
    for (const Id64 id : top) {
        selected.push_back(document.find(id)->handle());
    }
    auto& rendering = *document.world().service<dalmatian::RenderingService>();
    std::vector<std::string> stay;
    CommandScope edit(document, describe(document, "Drop", top));
    for (const Id64 id : top) {
        GameObject& object = *document.find(id);
        const Vec2 position = object.transform().worldPosition();
        std::vector<Handle<GameObject>> tree;
        forEachInTree(object, [&](GameObject& item) { tree.push_back(item.handle()); });
        const Rect picture = rendering.drawnBounds(tree).value_or(Rect{position.x, position.y, 0, 0});
        // An element of a canvas is not in the world.
        const auto distance = object.hasComponent<papillon::UIRect>()
                                  ? std::nullopt
                                  : boxer::distanceToGround(document.world(), object, settings,
                                                            {.ignored = selected, .picture = picture});
        if (!distance) {
            stay.push_back(object.name());
        } else if (constexpr float smallest = 1e-4f; std::abs(*distance) > smallest) {
            const Vec2 target{position.x, position.y - *distance};
            const GameObject* parent = object.parent();
            edit.object(id).set("transform.position", parent ? parent->transform().toLocal(target) : target);
        }
    }
    MUTT_TRY(edit.commit());
    return stay;
}

Result<void> deleteObjects(Document& document, std::span<const Id64> ids) {
    const std::vector<Id64> top = topmost(document, ids);
    CommandScope edit(document, describe(document, "Delete", top));
    for (const Id64 id : top) {
        edit.object(id).destroy();
    }
    return edit.commit();
}

Result<void> moveObjects(Document& document, std::span<const Id64> ids, Id64 parentId, int index, corgi::Keep keep) {
    const std::vector<Id64> top = topmost(document, ids);
    const GameObject* parent = parentId ? document.find(parentId) : nullptr;
    const auto siblings = childrenOf(document, parent);
    // The first one at this place that stays there.
    Id64 before;
    for (std::size_t i = index < 0 ? siblings.size() : static_cast<std::size_t>(index); i < siblings.size(); ++i) {
        if (std::ranges::find(top, siblings[i]->fileId()) == top.end()) {
            before = siblings[i]->fileId();
            break;
        }
    }
    CommandScope edit(document, describe(document, "Move", top));
    for (const Id64 id : top) {
        int place = -1;
        if (before) {
            const GameObject& object = *document.find(id);
            place = static_cast<int>(indexOf(document, *document.find(before)));
            // The index counts the siblings without the object itself.
            if (object.parent() == parent && static_cast<int>(indexOf(document, object)) < place) {
                --place;
            }
        }
        edit.object(id).setParent(parentId, keep, place);
    }
    return edit.commit();
}

Result<std::string> copyObjects(const Document& document, std::span<const Id64> ids) {
    Array list;
    std::optional<Error> error;
    for (const Id64 id : topmost(document, ids)) {
        forEachInTree(*document.find(id), [&](const GameObject& object) {
            auto data = corgi::writeObject(object);
            if (!data) {
                error = std::move(data).error();
                return;
            }
            if (object.parent()) {
                data->set("parent", object.parent()->fileId().toString());
            }
            list.push_back(std::move(data).value());
        });
    }
    if (error) {
        return *error;
    }
    Object file = collie::makeFile(clipboardFormat, clipboardVersion);
    file.set("objects", std::move(list));
    return collie::write(std::move(file));
}

bool isClipboardText(std::string_view text) {
    // Cheap enough to ask in every frame, even if the clipboard holds a whole book.
    return text.substr(0, 200).find(clipboardFormat) != std::string_view::npos;
}

Result<std::vector<Id64>> pasteObjects(Document& document, std::string_view text, std::string name) {
    MUTT_TRY_ASSIGN(Object file, collie::parseFile(text, clipboardFormat, clipboardVersion));
    Value* listed = file.find("objects");
    Array* list = listed ? listed->asArray() : nullptr;
    if (!list) {
        return Error(ErrorCode::InvalidData, "the copied data has no objects");
    }

    Remapper remapper(document);
    std::vector<Id64> originals;
    // The copied prefab instance that each object is in. What came from the prefab gets the same IDs as when the scene is
    // loaded, so that nothing changes after saving.
    std::unordered_map<Id64, Id64> instances;
    for (Value& item : *list) {
        Object* object = item.asObject();
        if (!object) {
            return Error(ErrorCode::InvalidData, "the copied data contains something that is not an object");
        }
        MUTT_TRY_ASSIGN(const Id64 old, idOf(*object, "id"));
        const Id64 outer = [&] {
            const auto parent = object->contains("parent") ? idOf(*object, "parent") : Result<Id64>(Id64{});
            const auto found = parent ? instances.find(*parent) : instances.end();
            return found != instances.end() ? found->second : Id64{};
        }();
        const auto wish = [&](const Object& data, Id64 instance) {
            const auto inPrefab = data.contains("prefabId") ? idOf(data, "prefabId") : Result<Id64>(Id64{});
            return instance && inPrefab && *inPrefab ? corgi::idInInstance(instance, *inPrefab) : Id64{};
        };
        const bool isInstance = object->contains("instance");
        if (isInstance && document.isPrefab()) {
            labrador::AssetManager& assets = document.engine().assets();
            const Value* link = object->find("instance");
            const Value* asset = link->asObject() ? link->asObject()->find("asset") : nullptr;
            MUTT_TRY_ASSIGN(const collie::AssetReference reference,
                            asset ? collie::readAssetReference(*asset)
                                  : Error(ErrorCode::InvalidData, "a copied instance has no prefab"));
            MUTT_TRY(corgi::checkNesting(assets, document.path(),
                                         assets.load<corgi::PrefabAsset>(reference, "the clipboard")));
        }
        MUTT_TRY_ASSIGN(const Id64 fresh, remapper.add(old, isInstance ? Id64{} : wish(*object, outer)));
        const Id64 instance = isInstance ? fresh : outer;
        instances[old] = instance;
        originals.push_back(old);
        object->set("id", fresh.toString());
        Value* listedComponents = object->find("components");
        Array none;
        Array* components = listedComponents ? listedComponents->asArray() : nullptr;
        for (Value& component : components ? *components : none) {
            if (Object* data = component.asObject()) {
                MUTT_TRY_ASSIGN(const Id64 oldId, idOf(*data, "id"));
                MUTT_TRY_ASSIGN(const Id64 freshId, remapper.add(oldId, wish(*data, instance)));
                data->set("id", freshId.toString());
            }
        }
    }

    std::vector<corgi::ObjectChange> changes;
    std::vector<Id64> top;
    // Where the next object goes under each parent.
    std::unordered_map<Id64, std::size_t> next;
    for (std::size_t i = 0; i < list->size(); ++i) {
        Object& object = *(*list)[i].asObject();
        remapper.references((*list)[i]);
        corgi::ObjectChange change{remapper.find(originals[i]), corgi::ObjectState{}};
        Id64 oldParent;
        if (object.contains("parent")) {
            MUTT_TRY_ASSIGN(oldParent, idOf(object, "parent"));
            object.erase("parent");
        }
        change.state->parent = remapper.find(oldParent);
        if (!change.state->parent) {
            const GameObject* parent = oldParent ? document.find(oldParent) : nullptr;
            // The root of a prefab stays the only one.
            change.state->parent = parent ? oldParent : parentFor(document, {});
            parent = document.find(change.state->parent);
            top.push_back(change.id);
            if (!next.contains(change.state->parent)) {
                std::size_t place = 0;
                bool found = false;
                for (const Id64 original : originals) {
                    const GameObject* sibling = document.find(original);
                    if (sibling && sibling->parent() == parent) {
                        place = std::max(place, indexOf(document, *sibling) + 1);
                        found = true;
                    }
                }
                next[change.state->parent] = found ? place : childrenOf(document, parent).size();
            }
        }
        change.state->index = next[change.state->parent]++;
        change.state->data = std::move(object);
        changes.push_back(std::move(change));
    }
    if (changes.empty()) {
        return top;
    }
    CommandScope edit(document, std::move(name));
    edit.insertObjects(changes);
    MUTT_TRY(edit.commit());
    document.updateInstances();  // they can have been copied before their prefab changed
    return top;
}

Result<std::vector<Id64>> duplicateObjects(Document& document, std::span<const Id64> ids) {
    MUTT_TRY_ASSIGN(const std::string text, copyObjects(document, ids));
    return pasteObjects(document, text, describe(document, "Duplicate", topmost(document, ids)));
}

}  // namespace mutt::shepherd
