#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <memory>
#include <optional>
#include <utility>

#include "describe.h"
#include "mutt/collie/serialize.h"
#include "mutt/corgi/prefab_edit.h"
#include "mutt/dachshund/tilemap.h"
#include "mutt/engine/check.h"
#include "mutt/husky/script.h"
#include "mutt/shepherd/asset_commands.h"
#include "mutt/shepherd/command.h"
#include "mutt/shepherd/document.h"
#include "mutt/shepherd/inspection.h"
#include "steps.h"
#include "tool_lists.h"

namespace mutt::kelpie {
namespace {

using collie::Array;
using collie::Kind;
using collie::Object;
using collie::PropertyType;
using collie::Value;
using collie::Var;
using corgi::GameObject;
using shepherd::CommandScope;
using shepherd::Document;

constexpr std::int64_t mostCells = 250'000;
// For what the engine keeps as an int.
constexpr double mostNumber = 1'000'000'000;
// Nothing that a system would run as a program.
constexpr std::array writable{".lua",  ".hlsl", ".hlsli", ".material", ".tileset", ".anim",
                              ".states", ".strings", ".txt", ".md", ".json", ".csv"};

// Except for what other programs take their steps from. No game needs these names.
bool isBuildFile(const std::string& path) {
    constexpr std::array names{"cmakelists.txt", "cmakepresets.json", "cmakeuserpresets.json", "package.json"};
    std::string name = shepherd::nameOf(path);
    std::ranges::transform(name, name.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    return std::ranges::find(names, name) != names.end();
}

using Made = decltype(Step::made);

std::string relative(const std::string& path) { return path.substr(std::string_view("res://").size()); }

// --- Values ---

// Reads references as files write them, for what is inside of other values.
class SceneReferences final : public collie::ReferenceReader {
public:
    explicit SceneReferences(const Document& document) : document_(document) {}

    Result<Var> object(const collie::FileReference& reference) override {
        const GameObject* found = reference.path.size() == 1 ? document_.find(reference.path.front()) : nullptr;
        if (!found) {
            return Error(ErrorCode::NotFound, "there is no such object");
        }
        return Var(collie::ObjectRef{found->handle().index, found->handle().generation});
    }
    Result<Var> component(const collie::FileReference& reference) override {
        const corgi::Component* found = reference.path.size() == 1 && reference.component
                                            ? shepherd::findComponent(document_, reference.path.front(), *reference.component)
                                            : nullptr;
        if (!found) {
            return Error(ErrorCode::NotFound, "there is no such component");
        }
        return Var(collie::ComponentRef{found->handle().index, found->handle().generation});
    }
    Result<Var> asset(const collie::AssetReference& reference, const std::string& type) override {
        labrador::AssetManager& assets = document_.engine().assets();
        const labrador::AssetEntry* entry =
            reference.id ? assets.index().find(reference.id) : assets.index().find(reference.path);
        if (entry && assets.typeOf(entry->path) != type) {
            return Error(ErrorCode::InvalidArgument,
                         std::format("{} is a {}, and not a {}", entry->path, assets.typeOf(entry->path), type));
        }
        if (!entry && !reference.path.starts_with("engine://")) {
            return Error(ErrorCode::NotFound, "there is no asset " + reference.path);
        }
        return Var(collie::AssetPointer(assets.loadUntyped(reference, type, "an edit")));
    }

private:
    const Document& document_;
};

// The opposite of describeValue: assets can be given as paths, and objects by name.
Result<Var> readValue(const Document& document, const PropertyType& type, const Value& value) {
    SceneReferences references(document);
    if (type.kind == Kind::Asset && value.asString()) {
        return references.asset({{}, *value.asString()}, type.assetType);
    }
    if ((type.kind == Kind::Object || type.kind == Kind::Component) && !value.isNull()) {
        const Object* given = value.asObject();
        const Value* id = given ? given->find("object") : &value;
        if (id && id->asString()) {
            MUTT_TRY_ASSIGN(const GameObject* const object, findObject(document, *id->asString()));
            if (type.kind == Kind::Object) {
                return Var(collie::ObjectRef{object->handle().index, object->handle().generation});
            }
            const Value* name = given ? given->find("component") : nullptr;
            const collie::TypeInfo* wanted =
                name && name->asString() ? document.world().registry().findByName(*name->asString()) : type.type;
            const corgi::Component* component = wanted ? object->getComponent(*wanted) : nullptr;
            if (!component) {
                return Error(ErrorCode::NotFound,
                             std::format("\"{}\" has no {}", object->name(), wanted ? wanted->name : "such component"));
            }
            return Var(collie::ComponentRef{component->handle().index, component->handle().generation});
        }
    }
    if (type.kind == Kind::Array && value.asArray()) {
        collie::VarList list;
        for (const Value& item : *value.asArray()) {
            MUTT_TRY_ASSIGN(Var read, readValue(document, *type.element, item));
            list.push_back(std::move(read));
        }
        return Var(std::move(list));
    }
    return collie::fromValue(type, value, &references);
}

// --- Changing a scene ---

// A component by its ID or type.
Result<corgi::Component*> componentOf(const GameObject& object, const std::string& name) {
    const auto id = Id64::parse(name);
    corgi::Component* found = nullptr;
    for (corgi::Component* component : object.allComponents()) {
        const bool isTransform = component == &object.transform();
        if (id ? component->fileId() == *id && !isTransform
               : component->typeName() == name || (isTransform && name == "transform")) {
            if (found) {
                return Error(ErrorCode::InvalidArgument,
                             std::format("\"{}\" has several components of the type {}. Use their IDs", object.name(), name));
            }
            found = component;
        }
    }
    if (!found) {
        return Error(ErrorCode::NotFound, std::format("\"{}\" has no component {}", object.name(), name));
    }
    return found;
}

// The names are those of ObjectEdit::set, such as "SpriteRenderer.tint". An empty value stands for the default.
Result<void> setProperty(CommandScope& edit, const Document& document, Id64 id, const std::string& name,
                         const Value* value) {
    const GameObject& object = *document.find(id);
    const std::size_t dot = name.find('.');
    if (dot == std::string::npos) {
        // Not a component, but a property of the object itself. All of them are plain values.
        if (!value) {
            edit.object(id).reset(name);
        } else if (value->asString()) {
            edit.object(id).set(name, *value->asString());
        } else if (value->asBool()) {
            edit.object(id).set(name, *value->asBool());
        } else {
            return Error(ErrorCode::InvalidArgument,
                         std::format("\"{}\" cannot be {}. Properties of components look like SpriteRenderer.tint", name,
                                     value->typeName()));
        }
        return edit.error() ? Result<void>(*edit.error()) : Result<void>();
    }
    MUTT_TRY_ASSIGN(corgi::Component* const component, componentOf(object, name.substr(0, dot)));
    std::string property = name.substr(dot + 1);
    const collie::TypeInfo* own = component->ownProperties();
    // As read_object calls them, or as files do.
    for (const std::string_view prefix : {"scriptProperties.", "properties."}) {
        if (property.starts_with(prefix)) {
            property = "properties." + property.substr(prefix.size());
            break;
        }
    }
    const bool isOwn = property.starts_with("properties.");
    const collie::Property* described =
        isOwn ? (own ? own->findProperty(property.substr(std::string_view("properties.").size())) : nullptr)
              : (component->type() ? component->type()->findProperty(property) : nullptr);
    const bool isTransform = component == &object.transform();
    std::optional<Var> read;
    if (value) {
        if (described) {
            auto converted = readValue(document, described->type, *value);
            if (!converted) {
                return std::move(converted).error().withContext(name);
            }
            read = std::move(converted).value();
        } else if (value->asBool()) {
            read = Var(*value->asBool());  // "enabled"
        }
    }
    if (!described && property != "enabled") {
        return Error(ErrorCode::NotFound,
                     std::format("{} has no property \"{}\". describe_component lists them", component->typeName(),
                                 property));
    }
    if (value && !read) {
        return Error(ErrorCode::InvalidArgument, name + " must be true or false");
    }
    if (isTransform) {
        const std::string path = "transform." + property;
        read ? edit.object(id).set(path, std::move(*read)) : edit.object(id).reset(path);
    } else {
        read ? edit.object(id).set(component->fileId(), property, std::move(*read))
             : edit.object(id).reset(component->fileId(), property);
    }
    return edit.error() ? Result<void>(*edit.error()) : Result<void>();
}

Result<void> setProperties(CommandScope& edit, const Document& document, Id64 id, const Object& values,
                           const std::string& prefix = {}) {
    for (const auto& [name, value] : values) {
        MUTT_TRY(setProperty(edit, document, id, prefix + name, &value));
    }
    return {};
}

Result<void> need(const Arguments& change, std::initializer_list<std::string_view> names,
                  std::initializer_list<std::string_view> others) {
    for (const std::string_view name : names) {
        if (!change.has(name)) {
            return Error(ErrorCode::InvalidArgument, std::format("\"{}\" is missing", name));
        }
    }
    for (const std::string_view name :
         {"object", "name", "parent", "index", "prefab", "position", "component", "components", "values", "properties"}) {
        const auto isName = [&](std::string_view other) { return other == name; };
        if (change.has(name) && std::ranges::none_of(names, isName) && std::ranges::none_of(others, isName)) {
            return Error(ErrorCode::InvalidArgument, std::format("\"{}\" has no meaning here", name));
        }
    }
    return {};
}

class SceneEdit {
public:
    SceneEdit(Document& document, CommandScope& edit) : document_(document), edit_(edit) {}

    Result<void> apply(const Arguments& change) {
        const std::string kind = change.text("do");
        if (kind == "add_object") {
            MUTT_TRY(need(change, {"name"}, {"parent", "index", "position", "components", "values"}));
            MUTT_TRY_ASSIGN(const Id64 parent, parentOf(change));
            const Id64 id =
                edit_.createObject(change.text("name"), parent, static_cast<int>(change.integer("index", -1))).id();
            MUTT_TRY(error());
            added_.push_back(id);
            edit_.object(id).set("transform.position", change.point("position", {}));
            for (const std::string& component : change.texts("components")) {
                edit_.object(id).addComponent(component);
                MUTT_TRY(error());
            }
            return setProperties(edit_, document_, id, change.map("values"));
        }
        if (kind == "add_prefab") {
            MUTT_TRY(need(change, {"prefab"}, {"name", "parent", "index", "position", "values"}));
            MUTT_TRY_ASSIGN(const Id64 parent, parentOf(change));
            const std::string prefab = change.text("prefab");
            if (document_.engine().assets().typeOf(prefab) != "Prefab") {
                return Error(ErrorCode::NotFound, "there is no prefab " + prefab);
            }
            const Id64 id = edit_.createInstance(prefab, parent, change.point("position", {}));
            MUTT_TRY(error());
            added_.push_back(id);
            if (change.has("index")) {
                edit_.object(id).setParent(parent, corgi::Keep::Local, static_cast<int>(change.integer("index", -1)));
            }
            if (change.has("name")) {
                edit_.object(id).set("name", change.text("name"));
            }
            MUTT_TRY(error());
            return setProperties(edit_, document_, id, change.map("values"));
        }
        if (!change.has("object")) {
            return Error(ErrorCode::InvalidArgument, "\"object\" is missing");
        }
        MUTT_TRY_ASSIGN(GameObject* const object, findObject(document_, change.text("object")));
        const Id64 id = object->fileId();
        if (kind == "remove_object") {
            MUTT_TRY(need(change, {"object"}, {}));
            if (document_.isPrefab() && !object->parent()) {
                return Error(ErrorCode::InvalidArgument, "a prefab cannot lose its topmost object");
            }
            edit_.object(id).destroy();
        } else if (kind == "move_object") {
            MUTT_TRY(need(change, {"object"}, {"parent", "index"}));
            Id64 parent = object->parent() ? object->parent()->fileId() : Id64{};
            if (change.has("parent")) {
                MUTT_TRY_ASSIGN(parent, parentOf(change));
            }
            edit_.object(id).setParent(parent, corgi::Keep::World, static_cast<int>(change.integer("index", -1)));
        } else if (kind == "add_component") {
            MUTT_TRY(need(change, {"object", "component"}, {"values"}));
            const Id64 component = edit_.object(id).addComponent(change.text("component"));
            MUTT_TRY(error());
            return setProperties(edit_, document_, id, change.map("values"), component.toString() + ".");
        } else if (kind == "remove_component") {
            MUTT_TRY(need(change, {"object", "component"}, {}));
            MUTT_TRY_ASSIGN(const corgi::Component* const component, componentOf(*object, change.text("component")));
            if (component == &object->transform()) {
                return Error(ErrorCode::InvalidArgument, "every object keeps its Transform");
            }
            edit_.object(id).removeComponent(component->fileId());
        } else if (kind == "set") {
            MUTT_TRY(need(change, {"object", "values"}, {}));
            return setProperties(edit_, document_, id, change.map("values"));
        } else {
            MUTT_TRY(need(change, {"object", "properties"}, {}));
            for (const std::string& name : change.texts("properties")) {
                MUTT_TRY(setProperty(edit_, document_, id, name, nullptr));
            }
        }
        return error();
    }

    const std::vector<Id64>& added() const { return added_; }

private:
    Result<void> error() const { return edit_.error() ? Result<void>(*edit_.error()) : Result<void>(); }

    // In a prefab, its topmost object takes the place of the top level.
    Result<Id64> parentOf(const Arguments& change) const {
        if (!change.text("parent").empty()) {
            MUTT_TRY_ASSIGN(const GameObject* const parent, findObject(document_, change.text("parent")));
            return parent->fileId();
        }
        return document_.isPrefab() ? document_.scene().roots().front()->fileId() : Id64{};
    }

    Document& document_;
    CommandScope& edit_;
    std::vector<Id64> added_;
};

// Opens a scene or prefab for one step, and saves it.
class OpenScene {
public:
    static Result<std::unique_ptr<OpenScene>> open(Workspace& workspace, const std::string& path) {
        if (!path.ends_with(".scene") && !path.ends_with(".prefab")) {
            return Error(ErrorCode::InvalidArgument, path + " is neither a scene nor a prefab");
        }
        MUTT_TRY_ASSIGN(std::string before, workspace.textToChange(path));
        std::unique_ptr<OpenScene> scene(new OpenScene(workspace, path, std::move(before)));
        MUTT_TRY(path.ends_with(".prefab") ? scene->document.openPrefab(path) : scene->document.open(path));
        return scene;
    }

    // Returns false if nothing has changed.
    Result<bool> save(Steps& steps, Made made = {}) {
        const shepherd::Command* command = document.history().nextUndo();
        if (!command) {
            return false;
        }
        const auto saved = [&]() -> Result<std::string> {
            if (document.isChangedOnDisk()) {
                return Error(ErrorCode::Unavailable, path_ + " was changed by another program at the same moment");
            }
            MUTT_TRY(document.save());
            return document.text();
        }();
        if (!saved) {
            // Files that belong to the step go back as well.
            if (const auto undone = document.undo(); !undone) {
                MUTT_LOG_ERROR("kelpie", "{}", undone.error().text());
            }
            return saved.error();
        }
        Step step{.name = command->name, .moves = command->moves, .texts = command->texts, .made = std::move(made)};
        step.texts.push_back({relative(path_), before_, *saved});
        steps.add(std::move(step));
        workspace_.knownTexts().insert_or_assign(path_, *saved);
        return true;
    }

    Document document;

private:
    OpenScene(Workspace& workspace, std::string path, std::string before)
        : document(workspace.engine()), workspace_(workspace), path_(std::move(path)), before_(std::move(before)) {}

    Workspace& workspace_;
    std::string path_;
    std::string before_;
};

Object nothingChanged() {
    Object result;
    result.set("changed", false);
    return result;
}

Result<Reply> editScene(Workspace& workspace, Steps& steps, const Arguments& arguments) {
    MUTT_TRY_ASSIGN(const auto scene, OpenScene::open(workspace, arguments.text("path")));
    Document& document = scene->document;
    std::vector<Id64> added;
    {
        CommandScope edit(document, arguments.text("name"));
        SceneEdit changes(document, edit);
        std::size_t number = 0;
        for (const Arguments& change : arguments.list("changes")) {
            ++number;
            if (auto applied = changes.apply(change); !applied) {
                return std::move(applied).error().withContext(
                    std::format("nothing was changed, because of change {} ({})", number, change.text("do")));
            }
        }
        added = changes.added();
        MUTT_TRY(edit.commit());
    }
    MUTT_TRY_ASSIGN(const bool changed, scene->save(steps));
    if (!changed) {
        return Reply{.data = nothingChanged()};
    }
    Object result;
    result.set("changed", true);
    Array objects;
    for (const Id64 id : added) {
        // An object can be added and removed in one step.
        if (const GameObject* object = document.find(id)) {
            Object entry;
            entry.set("id", id.toString());
            entry.set("path", pathOf(*object));
            objects.emplace_back(std::move(entry));
        }
    }
    if (!objects.empty()) {
        result.set("added", std::move(objects));
    }
    Array problems;
    for (const auto& root : document.scene().roots()) {
        corgi::forEachInTree(*root, [&](const GameObject& object) {
            if (const std::string problem = shepherd::problemOf(object); !problem.empty()) {
                problems.emplace_back(pathOf(object) + ": " + problem);
            }
        });
    }
    if (!problems.empty()) {
        result.set("problems", std::move(problems));
    }
    return Reply{.data = std::move(result)};
}

Result<Reply> createPrefab(Workspace& workspace, Steps& steps, const Arguments& arguments) {
    const std::string path = arguments.text("path");
    MUTT_TRY(workspace.realPath(path));
    if (!path.ends_with(".prefab")) {
        return Error(ErrorCode::InvalidArgument, "the name of a prefab must end with .prefab");
    }
    MUTT_TRY_ASSIGN(const auto scene, OpenScene::open(workspace, arguments.text("scene")));
    Document& document = scene->document;
    MUTT_TRY_ASSIGN(const GameObject* const object, findObject(document, arguments.text("object")));
    const Id64 id = object->fileId();
    MUTT_TRY_ASSIGN(const corgi::NewPrefab made, corgi::makePrefab(*object));
    MUTT_TRY_ASSIGN(shepherd::Command file, shepherd::stageFile(document, path, made.text));
    {
        CommandScope edit(document, "Create " + shepherd::nameOf(path));
        edit.changeFiles(std::move(file));
        edit.linkToPrefab(id, path);
        MUTT_TRY(edit.commit());
    }
    MUTT_TRY(scene->save(steps, {{relative(path), made.text}}));
    Object result;
    result.set("prefab", path);
    if (!made.cleared.empty()) {
        Array cleared;
        for (const std::string& name : made.cleared) {
            cleared.emplace_back(name);
        }
        result.set("emptyInPrefab", std::move(cleared));
        result.set("note", "These refer to other objects of the scene. Only the object in the scene keeps them");
    }
    return Reply{.data = std::move(result)};
}

Result<Reply> paintTiles(Workspace& workspace, Steps& steps, const Arguments& arguments) {
    MUTT_TRY_ASSIGN(const auto scene, OpenScene::open(workspace, arguments.text("scene")));
    Document& document = scene->document;
    MUTT_TRY_ASSIGN(const GameObject* const object, findObject(document, arguments.text("object")));
    auto* const map = object->getComponent<dachshund::Tilemap>();
    if (!map) {
        return Error(ErrorCode::NotFound, std::format("\"{}\" has no Tilemap", object->name()));
    }
    std::vector<dachshund::CellTile> cells;
    std::int64_t count = 0;
    for (const Arguments& area : arguments.list("areas")) {
        const Vec2 from = area.point("from", {});
        const Vec2 to = area.point("to", from);
        for (const float number : {from.x, from.y, to.x, to.y}) {
            if (number != std::floor(number) || std::abs(number) > 1'000'000.0f) {
                return Error(ErrorCode::InvalidArgument, "cells have whole numbers, up to a million");
            }
        }
        const auto cellOf = [](Vec2 at) {
            return dachshund::Cell{static_cast<std::int32_t>(at.x), static_cast<std::int32_t>(at.y)};
        };
        const auto covered = dachshund::CellArea::between(cellOf(from), cellOf(to));
        count += (std::int64_t{covered.high.x} - covered.low.x + 1) * (std::int64_t{covered.high.y} - covered.low.y + 1);
        if (count > mostCells) {
            return Error(ErrorCode::InvalidArgument, std::format("one step can paint at most {} cells", mostCells));
        }
        const dachshund::PlacedTile tile(static_cast<int>(area.integer("tile", -1)),
                                         {area.flag("flip_x"), static_cast<int>(area.integer("rotation", 0))});
        for (std::int32_t y = covered.low.y; y <= covered.high.y; ++y) {
            for (std::int32_t x = covered.low.x; x <= covered.high.x; ++x) {
                cells.push_back({{x, y}, tile});
            }
        }
    }
    {
        CommandScope edit(document, "Paint " + object->name());
        edit.object(object->fileId()).setTiles(map->fileId(), cells);
        MUTT_TRY(edit.commit());
    }
    MUTT_TRY_ASSIGN(const bool changed, scene->save(steps));
    Object result;
    result.set("changed", changed);
    if (const auto used = map->usedArea()) {
        result.set("usedFrom", Array{used->low.x, used->low.y});
        result.set("usedTo", Array{used->high.x, used->high.y});
    }
    return Reply{.data = std::move(result)};
}

// --- Files ---

// Carries out a command that only changes files.
Result<void> changeFiles(Document& document, Steps& steps, shepherd::Command command,
                         Made made = {}) {
    MUTT_TRY(document.changeFiles(command));
    steps.add({.name = command.name,
               .moves = std::move(command.moves),
               .texts = std::move(command.texts),
               .made = std::move(made)});
    return {};
}

// Loads a file again, so that its mistakes are logged.
Result<void> checkAsset(Workspace& workspace, const std::string& path) {
    labrador::AssetManager& assets = workspace.engine().assets();
    const std::string type = assets.typeOf(path);
    if (type.empty()) {
        return {};
    }
    const auto slot = assets.loadUntyped({{}, path}, type, "the check after writing it");
    if (type == husky::ScriptAsset::assetTypeName && slot->isLoaded()) {
        return checkScript(workspace.engine(), path);
    }
    return {};
}

std::string withLineEnds(const std::string& text) {
    std::string result;
    for (std::size_t i = 0; i < text.size(); ++i) {
        result += text[i] == '\n' && (i == 0 || text[i - 1] != '\r') ? "\r\n" : std::string(1, text[i]);
    }
    return result;
}

Result<Reply> writeFile(Workspace& workspace, Steps& steps, const Arguments& arguments) {
    const std::string path = arguments.text("path");
    MUTT_TRY_ASSIGN(const std::string file, workspace.realPath(path));
    if (path.ends_with(".scene") || path.ends_with(".prefab")) {
        return Error(ErrorCode::InvalidArgument, "scenes and prefabs are changed with edit_scene");
    }
    if (path.ends_with(".meta")) {
        return Error(ErrorCode::InvalidArgument, "the settings of an asset are changed with manage_asset");
    }
    if (path != "res://project.mutt" && std::ranges::find(writable, labrador::extensionOf(path)) == writable.end()) {
        return Error(ErrorCode::InvalidArgument,
                     "only scripts, shaders, and other text files of a game can be written, and not " +
                         shepherd::nameOf(path));
    }
    if (isBuildFile(path)) {
        return Error(ErrorCode::InvalidArgument, shepherd::nameOf(path) + " tells other programs what to run");
    }
    const bool isPart = arguments.has("old") || arguments.has("new");
    if (isPart == arguments.has("text") || arguments.has("old") != arguments.has("new")) {
        return Error(ErrorCode::InvalidArgument, "give either \"text\", or both \"old\" and \"new\"");
    }

    Document document(workspace.engine());
    if (!workspace.files().isFile(file)) {
        if (isPart) {
            return Error(ErrorCode::NotFound, path + " does not exist");
        }
        const std::string text = arguments.text("text");
        MUTT_TRY_ASSIGN(shepherd::Command command, shepherd::stageFile(document, path, text));
        MUTT_TRY(changeFiles(document, steps, std::move(command), {{relative(path), text}}));
        workspace.knownTexts().insert_or_assign(path, text);
    } else {
        MUTT_TRY_ASSIGN(const std::string before, workspace.textToChange(path));
        const bool hasReturns = before.find("\r\n") != std::string::npos;
        const auto given = [&](std::string_view name) {
            return hasReturns ? withLineEnds(arguments.text(name)) : arguments.text(name);
        };
        std::string after;
        if (isPart) {
            const std::string old = given("old");
            const std::size_t at = old.empty() ? std::string::npos : before.find(old);
            if (at == std::string::npos) {
                return Error(ErrorCode::NotFound, path + " does not contain the old text");
            }
            if (before.find(old, at + 1) != std::string::npos) {
                return Error(ErrorCode::InvalidArgument,
                             path + " contains the old text more than once. Give more of what is around it");
            }
            after = before;
            after.replace(at, old.size(), given("new"));
        } else {
            if (!workspace.knownTexts().contains(path)) {
                return Error(ErrorCode::Unavailable, path + " exists already. Read it before you replace all of it");
            }
            after = given("text");
        }
        if (after == before) {
            return Reply{.data = nothingChanged()};
        }
        shepherd::Command command{.name = "Change " + shepherd::nameOf(path)};
        command.texts.push_back({relative(path), before, after});
        MUTT_TRY(changeFiles(document, steps, std::move(command)));
        workspace.knownTexts().insert_or_assign(path, std::move(after));
    }
    Object result;
    result.set("changed", true);
    // The file is written in either case, because the next step can repair it.
    if (const auto checked = checkAsset(workspace, path); !checked) {
        result.set("problem", checked.error().text());
    }
    return Reply{.data = std::move(result)};
}

Result<Reply> manageAsset(Workspace& workspace, Steps& steps, const Arguments& arguments) {
    const std::string action = arguments.text("action");
    const std::string path = arguments.text("path");
    const std::string to = arguments.text("to");
    MUTT_TRY_ASSIGN(const std::string file, workspace.realPath(path));
    if (path.ends_with(".meta") || to.ends_with(".meta")) {
        return Error(ErrorCode::InvalidArgument, "a .meta file belongs to its asset, and follows it by itself");
    }
    if ((action == "move") != arguments.has("to") || (action == "settings") != arguments.has("settings")) {
        return Error(ErrorCode::InvalidArgument, "\"to\" belongs to move, and \"settings\" to settings");
    }
    Document document(workspace.engine());
    // What the commands of Shepherd did is in the history of this document.
    const auto remember = [&](Made made = {}) {
        if (const shepherd::Command* command = document.history().nextUndo()) {
            steps.add({.name = command->name, .moves = command->moves, .texts = command->texts, .made = std::move(made)});
            return true;
        }
        return false;
    };
    Object result;
    if (action == "create_folder") {
        MUTT_TRY(shepherd::createFolder(document, shepherd::folderOf(path), shepherd::nameOf(path)));
        result.set("changed", remember({{relative(path), std::nullopt}}));
        return Reply{.data = std::move(result)};
    }
    if (action == "create_scene") {
        if (!path.ends_with(".scene")) {
            return Error(ErrorCode::InvalidArgument, "the name of a scene must end with .scene");
        }
        if (workspace.files().isFile(file)) {
            return Error(ErrorCode::AlreadyExists, path + " exists already");
        }
        MUTT_TRY_ASSIGN(const std::string created,
                        shepherd::createScene(document, shepherd::folderOf(path), shepherd::nameOf(path)));
        MUTT_TRY_ASSIGN(const std::string text, workspace.readText(created));
        result.set("changed", remember({{relative(created), text}}));
        result.set("note", "The scene has one object, a Camera");
        return Reply{.data = std::move(result)};
    }
    if (!workspace.files().isFile(file) && !workspace.files().isFolder(file)) {
        return Error(ErrorCode::NotFound, path + " does not exist");
    }
    if (action == "settings") {
        const labrador::AssetEntry* entry = workspace.engine().assets().index().find(path);
        if (!entry) {
            return Error(ErrorCode::NotFound, path + " is not an asset");
        }
        const std::string type = workspace.engine().assets().settingsTypeOf(path);
        const collie::TypeInfo* described = workspace.engine().registry().findByName(type);
        if (!described) {
            return Error(ErrorCode::Unsupported, path + " has no settings");
        }
        Object settings = entry->settings;
        for (const auto& [name, value] : arguments.map("settings")) {
            const collie::Property* property = described->findProperty(name);
            if (!property) {
                return Error(ErrorCode::NotFound, std::format("there is no setting \"{}\". describe_component lists those of "
                                                              "{}",
                                                              name, type));
            }
            if (value.isNull()) {
                settings.erase(name);
                continue;
            }
            // Assets can be given as paths here, too.
            MUTT_TRY_ASSIGN(const Var read, readValue(document, property->type, value));
            MUTT_TRY_ASSIGN(Value written, collie::toValue(property->type, read, nullptr));
            settings.set(name, std::move(written));
        }
        MUTT_TRY(shepherd::changeSettings(document, path, std::move(settings)));
        result.set("changed", remember());
        MUTT_TRY(checkAsset(workspace, path));
        return Reply{.data = std::move(result)};
    }
    if (action == "delete") {
        if (workspace.knownTexts().contains(path)) {
            MUTT_TRY(workspace.textToChange(path));
        }
        const std::vector<std::string> users = shepherd::findUses(document, std::array{path});
        MUTT_TRY(shepherd::deleteAssets(document, std::array{path}));
        result.set("changed", remember());
        Array missing;
        for (const std::string& user : users) {
            if (!user.empty()) {
                missing.emplace_back(user);
            }
        }
        if (!missing.empty()) {
            result.set("stillUsedBy", std::move(missing));
        }
        return Reply{.data = std::move(result)};
    }
    // Moving
    MUTT_TRY(workspace.realPath(to));
    if (isBuildFile(to)) {
        return Error(ErrorCode::InvalidArgument, shepherd::nameOf(to) + " tells other programs what to run");
    }
    std::vector<std::string> scripts;
    if (shepherd::folderOf(path) == shepherd::folderOf(to)) {
        MUTT_TRY_ASSIGN(scripts, shepherd::renameAsset(document, path, shepherd::nameOf(to)));
    } else if (shepherd::nameOf(path) == shepherd::nameOf(to)) {
        MUTT_TRY_ASSIGN(scripts, shepherd::moveAssets(document, std::array{path}, shepherd::folderOf(to)));
    } else {
        return Error(ErrorCode::InvalidArgument, "move it to another folder and give it a new name in two steps");
    }
    result.set("changed", remember());
    if (!scripts.empty()) {
        Array list;
        for (const std::string& script : scripts) {
            list.emplace_back(script);
        }
        result.set("codeWithOldPath", std::move(list));
    }
    return Reply{.data = std::move(result)};
}

Reply stepReply(const char* what, const std::string& name) {
    Object result;
    result.set(what, name);
    return {.data = std::move(result)};
}

}  // namespace

std::vector<Tool> changingTools(Workspace& workspace) {
    using Type = Argument::Type;
    const auto steps = std::make_shared<Steps>(workspace);
    const auto bind = [&workspace, steps](Result<Reply> (*function)(Workspace&, Steps&, const Arguments&)) {
        return [&workspace, steps, function](const Arguments& arguments) { return function(workspace, *steps, arguments); };
    };
    const Argument scene{"scene", Type::Text, "A scene or prefab, such as res://scenes/main.scene", true};
    return {
        {.name = "edit_scene",
         .title = "Edit a scene",
         .description =
             "Changes a scene or prefab. All changes are one step that can be undone, and are saved at once. If one of them "
             "has a mistake, none is made. Objects are named by ID or path in the tree, also those that an earlier change "
             "has just added.",
         .arguments =
             {{"path", Type::Text, "Such as res://scenes/main.scene", true},
              {"name", Type::Text, "What the step does, such as: Add a door", true},
              {.name = "changes",
               .type = Type::List,
               .description = "Carried out in this order",
               .required = true,
               .fields =
                   {{.name = "do",
                     .type = Type::Text,
                     .description =
                         "add_object needs name. add_prefab needs prefab. remove_object and move_object need object. "
                         "add_component and remove_component need object and component. set needs object and values. "
                         "reset needs object and properties, which get their default values",
                     .required = true,
                     .choices = {"add_object", "add_prefab", "remove_object", "move_object", "add_component",
                                 "remove_component", "set", "reset"}},
                    {"object", Type::Text, "The object to change"},
                    {"name", Type::Text, "Of a new object"},
                    {"parent", Type::Text, "Empty for the top level. A moved object stays where it is in the world"},
                    {"index", Type::Integer, "The place among its siblings, from 0. The last one if it is left out", false,
                     0, mostNumber},
                    {"prefab", Type::Text, "Such as res://prefabs/tree.prefab"},
                    {"position", Type::Point, "Of a new object, relative to its parent"},
                    {"component", Type::Text, "A type such as SpriteRenderer, or the ID of a component"},
                    {"components", Type::Texts, "Types for a new object"},
                    {"values", Type::Map,
                     "New values by name, such as {\"SpriteRenderer.tint\": \"#FF0000\", \"transform.position\": [1, 2], "
                     "\"Script.script\": \"res://scripts/door.lua\", \"Script.properties.speed\": 3, \"active\": false}. "
                     "For add_component without the type, such as {\"tint\": \"#FF0000\"}. Assets are paths, and objects "
                     "are IDs or paths in the tree"},
                    {"properties", Type::Texts, "Such as SpriteRenderer.tint"}}}},
         .changes = true,
         .run = bind(editScene)},
        {.name = "create_prefab",
         .title = "Create a prefab",
         .description = "Makes a prefab of an object and everything below it. The object becomes an instance of it.",
         .arguments = {scene,
                       {"object", Type::Text, "Its ID, or its path in the tree", true},
                       {"path", Type::Text, "Of the new file, such as res://prefabs/tree.prefab", true}},
         .changes = true,
         .run = bind(createPrefab)},
        {.name = "paint_tiles",
         .title = "Paint tiles",
         .description = "Fills rectangles of a Tilemap with tiles, or clears them, as one step. Later areas are painted over "
                        "earlier ones. Cell [0, 0] begins at the position of the object, and y grows upwards.",
         .arguments = {scene,
                       {"object", Type::Text, "The object with the Tilemap", true},
                       {.name = "areas",
                        .type = Type::List,
                        .description = "The rectangles",
                        .required = true,
                        .fields = {{"from", Type::Point, "A corner cell, such as [0, 0]", true},
                                   {"to", Type::Point, "The opposite corner. The same cell if it is left out"},
                                   {"tile", Type::Integer,
                                    "The number of the tile in the tileset, from 0 at the top left, or -1 to clear", true,
                                    -1, mostNumber},
                                   {"flip_x", Type::Flag, "Mirrored"},
                                   {.name = "rotation",
                                    .type = Type::Integer,
                                    .description = "0, 90, 180, or 270 degrees counterclockwise",
                                    .min = 0,
                                    .max = 270}}}},
         .changes = true,
         .run = bind(paintTiles)},
        {.name = "write_file",
         .title = "Write a file",
         .description = "Writes a text file such as a script, shader, or tileset, or replaces one part of it. The answer has "
                        "the mistakes that the engine finds in it. Not for scenes and prefabs.",
         .arguments = {{"path", Type::Text, "Such as res://scripts/player.lua", true},
                       {"text", Type::Text, "The whole content"},
                       {"old", Type::Text, "In place of text: a part that is in the file exactly once"},
                       {"new", Type::Text, "What replaces it"}},
         .changes = true,
         .run = bind(writeFile)},
        {.name = "manage_asset",
         .title = "Manage assets",
         .description = "Creates folders and scenes, moves, renames, and deletes files and folders, and changes the import "
                        "settings of an asset. References in scenes follow a moved file. Deleted files are kept in the "
                        "project's trash for 30 days.",
         .arguments = {{.name = "action",
                        .type = Type::Text,
                        .description = "What to do",
                        .required = true,
                        .choices = {"create_folder", "create_scene", "move", "delete", "settings"}},
                       {"path", Type::Text, "The file or folder", true},
                       {"to", Type::Text, "For move: the new path, with either another folder or another name"},
                       {"settings", Type::Map, "For settings: new values by name. null goes back to the default"}},
         .changes = true,
         .run = bind(manageAsset)},
        {.name = "undo",
         .title = "Undo",
         .description = "Undoes the last step that these tools made. Can be repeated.",
         .changes = true,
         .run = [steps](const Arguments&) -> Result<Reply> {
             MUTT_TRY_ASSIGN(const std::string name, steps->undo());
             return stepReply("undone", name);
         }},
        {.name = "redo",
         .title = "Redo",
         .description = "Makes the last undone step again.",
         .changes = true,
         .run = [steps](const Arguments&) -> Result<Reply> {
             MUTT_TRY_ASSIGN(const std::string name, steps->redo());
             return stepReply("redone", name);
         }},
    };
}

}  // namespace mutt::kelpie
