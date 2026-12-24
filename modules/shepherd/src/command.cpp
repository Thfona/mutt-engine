#include "mutt/shepherd/command.h"

#include <algorithm>
#include <format>
#include <span>

#include "mutt/basenji/assert.h"
#include "mutt/beagle/log.h"
#include "mutt/corgi/prefab_edit.h"
#include "mutt/dachshund/tilemap.h"

namespace mutt::shepherd {

using corgi::Component;
using corgi::GameObject;

// --- ObjectEdit --------------------------------------------------------------------------------------------------

ObjectEdit& ObjectEdit::set(std::string_view path, collie::Var value) {
    change(path, std::move(value));
    return *this;
}

ObjectEdit& ObjectEdit::reset(std::string_view path) {
    change(path, std::nullopt);
    return *this;
}

ObjectEdit& ObjectEdit::set(Id64 id, std::string_view property, collie::Var value) {
    if (Component* target = component(id)) {
        change(*target, property, std::move(value));
    }
    return *this;
}

ObjectEdit& ObjectEdit::reset(Id64 id, std::string_view property) {
    if (Component* target = component(id)) {
        change(*target, property, std::nullopt);
    }
    return *this;
}

Component* ObjectEdit::component(Id64 id) const {
    if (Component* found = findComponent(scope_->scene_, id_, id)) {
        return found;
    }
    scope_->fail(Error(ErrorCode::NotFound, std::format("there is no component {}", id.toString())));
    return nullptr;
}

void ObjectEdit::change(std::string_view path, std::optional<collie::Var> value) {
    GameObject* object = scope_->scene_.find(id_);
    if (!object) {
        scope_->fail(Error(ErrorCode::NotFound, std::format("there is no object {}", id_.toString())));
        return;
    }
    const std::size_t dot = path.find('.');
    if (dot != std::string_view::npos) {
        const std::string_view name = path.substr(0, dot);
        const collie::TypeInfo* type =
            scope_->scene_.world().registry().findByName(name == "transform" ? "Transform" : name);
        Component* target =
            type && type->kind == collie::TypeKind::Component ? object->getComponent(*type) : nullptr;
        if (!target) {
            scope_->fail(Error(ErrorCode::NotFound, std::format("\"{}\" has no {}", object->name(), name)));
            return;
        }
        change(*target, path.substr(dot + 1), std::move(value));
        return;
    }
    scope_->touch(*object);
    const auto flag = [&](bool fallback) -> std::optional<bool> {
        const bool* given = value ? value->get<bool>() : &fallback;
        if (!given) {
            scope_->fail(collie::wrongType("true or false", *value).withContext(std::string(path)));
        }
        return given ? std::optional(*given) : std::nullopt;
    };
    if (path == "name") {
        const std::string fallback = "GameObject";
        if (const std::string* name = value ? value->get<std::string>() : &fallback) {
            object->setName(*name);
        } else {
            scope_->fail(collie::wrongType("text", *value).withContext("name"));
        }
    } else if (path == "active") {
        if (const auto active = flag(true)) {
            object->setActive(*active);
        }
    } else if (path == "runWhilePaused") {
        if (const auto run = flag(false)) {
            object->setRunWhilePaused(*run);
        }
    } else if (path == "persistent") {
        if (const auto persistent = flag(false)) {
            if (auto result = object->setPersistent(*persistent); !result) {
                scope_->fail(std::move(result).error());
            }
        }
    } else {
        scope_->fail(Error(ErrorCode::NotFound, std::format("a GameObject has no \"{}\" that can be changed", path)));
    }
}

void ObjectEdit::change(Component& component, std::string_view name, std::optional<collie::Var> value) {
    scope_->touch(component.gameObject());
    const bool isTransform = &component == &component.transform();
    if (name == "enabled" && !isTransform) {
        const bool fallback = true;
        if (const bool* enabled = value ? value->get<bool>() : &fallback) {
            component.setEnabled(*enabled);
        } else {
            scope_->fail(collie::wrongType("true or false", *value).withContext("enabled"));
        }
        return;
    }
    constexpr std::string_view ownPrefix = "properties.";
    const collie::TypeInfo* own = component.ownProperties();
    const collie::Property* property =
        own && name.starts_with(ownPrefix) ? own->findProperty(name.substr(ownPrefix.size()))
        : component.type()                 ? component.type()->findProperty(name)
                                           : nullptr;
    if (!property || property->readOnly) {
        scope_->fail(Error(ErrorCode::NotFound,
                           std::format("{} has no property \"{}\" that can be changed", component.typeName(), name)));
        return;
    }
    auto result = property->set(collie::TypeInfo::pointer(component), value ? std::move(*value) : property->defaultValue);
    if (!result) {
        scope_->fail(std::move(result).error().withContext(std::format("{}.{}", component.typeName(), name)));
        return;
    }
    // Another script can need other components.
    if (own) {
        component.gameObject().addRequirements(component.requirements());
    }
}

ObjectEdit& ObjectEdit::setTiles(Id64 id, std::span<const dachshund::CellTile> cells) {
    auto* tilemap = findTilemap(scope_->scene_, id_, id);
    if (!tilemap) {
        scope_->fail(Error(ErrorCode::NotFound, std::format("there is no tilemap {}", id.toString())));
        return *this;
    }
    // Once the object is touched, its data already has the map as it was then.
    const bool record = scope_->document_ && !scope_->touched_.contains(id_);
    std::vector<dachshund::CellTile> before;
    if (record) {
        before.reserve(cells.size());
        for (const dachshund::CellTile& cell : cells) {
            before.push_back({cell.cell, tilemap->getTile(cell.cell.x, cell.cell.y)});
        }
    }
    if (auto result = tilemap->setTiles(cells); !result) {
        scope_->fail(std::move(result).error());
        return *this;
    }
    if (record) {
        auto& changed = scope_->tiles_[{id_, id}];
        for (std::size_t i = 0; i < cells.size(); ++i) {
            changed.try_emplace(cells[i].cell, CommandScope::Cells{before[i].tile, 0}).first->second.after = cells[i].tile;
        }
    }
    return *this;
}

ObjectEdit& ObjectEdit::setParent(Id64 parentId, corgi::Keep keep, int index) {
    if (scope_->refuseWhileRunning()) {
        return *this;
    }
    GameObject* object = scope_->scene_.find(id_);
    GameObject* parent = parentId ? scope_->scene_.find(parentId) : nullptr;
    if (!object || (parentId && !parent)) {
        scope_->fail(Error(ErrorCode::NotFound, "the object or its new parent does not exist"));
        return *this;
    }
    scope_->rememberPlaces();
    scope_->touch(*object);
    scope_->moved_.insert(id_);
    if (auto result = object->setParent(parent, keep, index); !result) {
        scope_->fail(std::move(result).error());
    }
    return *this;
}

Id64 ObjectEdit::addComponent(std::string_view typeName) {
    if (scope_->refuseWhileRunning()) {
        return {};
    }
    GameObject* object = scope_->scene_.find(id_);
    const collie::TypeInfo* type = scope_->scene_.world().registry().findByName(typeName);
    if (!object || !type) {
        scope_->fail(Error(ErrorCode::NotFound, std::format("there is no {} {}", object ? "component called" : "object",
                                                            object ? std::string(typeName) : id_.toString())));
        return {};
    }
    scope_->touch(*object);
    auto component = object->addComponent(*type);
    if (!component) {
        scope_->fail(std::move(component).error());
        return {};
    }
    return (*component)->fileId();
}

ObjectEdit& ObjectEdit::removeComponent(Id64 id) {
    if (scope_->refuseWhileRunning()) {
        return *this;
    }
    if (Component* target = component(id)) {
        scope_->touchAll();
        if (auto result = target->destroy(); !result) {
            scope_->fail(std::move(result).error());
        }
        scope_->scene_.world().applyDestruction();
    }
    return *this;
}

ObjectEdit& ObjectEdit::removeUnusedProperty(Id64 id, std::string_view name) {
    if (Component* target = component(id)) {
        scope_->touch(target->gameObject());
        target->removeUnusedProperty(name);
    }
    return *this;
}

void ObjectEdit::destroy() {
    if (scope_->refuseWhileRunning()) {
        return;
    }
    GameObject* object = scope_->scene_.find(id_);
    if (!object) {
        return;  // deleted together with its parent
    }
    scope_->rememberPlaces();
    scope_->touchAll();
    object->destroy();
    scope_->scene_.world().applyDestruction();
}

// --- CommandScope ------------------------------------------------------------------------------------------------

CommandScope::CommandScope(Document& document, std::string name)
    : scene_(document), document_(&document), name_(std::move(name)) {
    MUTT_ASSERT_MSG(!document_->editing_, "another command is still open");
    document_->editing_ = true;
}

CommandScope::CommandScope(SceneObjects& running, std::string name) : scene_(running), name_(std::move(name)) {}

CommandScope::~CommandScope() {
    cancel();
}

ObjectEdit CommandScope::object(Id64 id) {
    if (!scene_.find(id)) {
        fail(Error(ErrorCode::NotFound, std::format("there is no object {}", id.toString())));
    }
    return {*this, id};
}

ObjectEdit CommandScope::createObject(std::string name, Id64 parentId, int index) {
    if (refuseWhileRunning()) {
        return {*this, {}};
    }
    GameObject* parent = parentId ? scene_.find(parentId) : nullptr;
    if (parentId && !parent) {
        fail(Error(ErrorCode::NotFound, std::format("there is no object {}", parentId.toString())));
    }
    rememberPlaces();
    GameObject* object = scene_.scene().createObject(std::move(name), parent);
    const Id64 id = object->fileId();
    touchNew(id);
    if (index >= 0) {
        if (auto result = object->setParent(parent, corgi::Keep::Local, index); !result) {
            fail(std::move(result).error());
        }
    }
    return {*this, id};
}

void CommandScope::insertObjects(std::span<const corgi::ObjectChange> objects) {
    if (refuseWhileRunning()) {
        return;
    }
    MUTT_ASSERT_MSG(open_, "the command is finished");
    rememberPlaces();
    for (const corgi::ObjectChange& object : objects) {
        MUTT_ASSERT_MSG(!scene_.find(object.id), "an object with this ID exists already");
        touchNew(object.id);
    }
    if (auto result = corgi::applyChanges(scene_.scene(), objects); !result) {
        fail(std::move(result).error());
    }
}

Id64 CommandScope::createInstance(const std::string& prefab, Id64 parentId, Vec2 position) {
    if (refuseWhileRunning()) {
        return {};
    }
    if (document_->isPrefab()) {
        labrador::AssetManager& assets = scene_.world().assets();
        if (auto allowed = corgi::checkNesting(assets, document_->path(), assets.load<corgi::PrefabAsset>(prefab));
            !allowed) {
            fail(std::move(allowed).error());
            return {};
        }
    }
    GameObject* parent = parentId ? scene_.find(parentId) : nullptr;
    rememberPlaces();
    auto created = scene_.world().instantiate(prefab, {.position = position, .parent = parent});
    if (!created) {
        fail(std::move(created).error());
        return {};
    }
    forEachInTree(**created, [&](const GameObject& object) { touchNew(object.fileId()); });
    return (*created)->fileId();
}

void CommandScope::change(std::span<const corgi::ObjectChange> changes) {
    if (refuseWhileRunning()) {
        return;
    }
    rememberPlaces();
    touchAll();
    for (const corgi::ObjectChange& change : changes) {
        const auto place = placesBefore_->find(change.id);
        if (place == placesBefore_->end()) {
            touchNew(change.id);
        } else if (change.state && change.state->parent != place->second.parent) {
            moved_.insert(change.id);
        }
    }
    if (auto result = corgi::applyChanges(scene_.scene(), changes); !result) {
        fail(std::move(result).error());
    }
}

void CommandScope::changeFiles(Command files) {
    if (error_ || refuseWhileRunning()) {
        return;
    }
    MUTT_ASSERT_MSG(!files_.changesFiles(), "the files of a command change only once");
    if (auto result = document_->applyFiles(files, true); !result) {
        fail(std::move(result).error());
        return;
    }
    files_ = std::move(files);
}

void CommandScope::linkToPrefab(Id64 id, const std::string& path) {
    GameObject* object = scene_.find(id);
    if (error_ || refuseWhileRunning() || !object) {
        return;
    }
    touchTree(*object);
    const auto prefab = scene_.world().assets().load<corgi::PrefabAsset>(path);
    if (auto result = corgi::linkToPrefab(*object, prefab); !result) {
        fail(std::move(result).error());
    }
}

void CommandScope::unlinkFromPrefab(Id64 id) {
    GameObject* object = scene_.find(id);
    if (refuseWhileRunning() || !object) {
        return;
    }
    touchTree(*object);
    corgi::unlinkFromPrefab(*object);
}

void CommandScope::touchNew(Id64 id) {
    touched_.insert(id);
    before_.emplace_back(id, std::nullopt);
}

void CommandScope::touchTree(const GameObject& root) {
    forEachInTree(root, [&](const GameObject& object) { touch(object); });
}

void CommandScope::touch(const GameObject& object) {
    MUTT_ASSERT_MSG(open_, "the command is finished");
    if (!document_) {
        return;
    }
    if (!touched_.insert(object.fileId()).second) {
        return;
    }
    auto data = corgi::writeObject(object);
    if (!data) {
        fail(std::move(data).error());
        touched_.erase(object.fileId());
        return;
    }
    before_.emplace_back(object.fileId(), std::move(data).value());
}

void CommandScope::touchAll() {
    deleted_ = true;
    for (const auto& root : scene_.scene().roots()) {
        forEachInTree(*root, [&](const GameObject& object) { touch(object); });
    }
}

void CommandScope::rememberPlaces() {
    if (!placesBefore_) {
        placesBefore_ = places();
    }
}

CommandScope::Places CommandScope::places() const {
    Places result;
    const auto add = [&](const auto& self, std::span<const std::unique_ptr<GameObject>> siblings, Id64 parent) -> void {
        for (std::size_t i = 0; i < siblings.size(); ++i) {
            result.emplace(siblings[i]->fileId(), Place{parent, i});
            self(self, siblings[i]->children(), siblings[i]->fileId());
        }
    };
    add(add, scene_.scene().roots(), {});
    return result;
}

bool CommandScope::refuseWhileRunning() {
    if (!document_) {
        fail(Error(ErrorCode::Unavailable, "a running game allows only its values to be changed"));
    }
    return document_ == nullptr;
}

void CommandScope::fail(Error error) {
    if (!error_) {
        error_ = std::move(error);
    }
}

std::vector<TilePatch> CommandScope::tilePatches() const {
    std::vector<TilePatch> patches;
    for (const auto& [place, cells] : tiles_) {
        TilePatch patch{.object = place.first, .component = place.second};
        for (const auto& [cell, tiles] : cells) {
            if (tiles.before != tiles.after) {
                patch.before.push_back({cell, tiles.before});
                patch.after.push_back({cell, tiles.after});
            }
        }
        if (!patch.before.empty()) {
            patches.push_back(std::move(patch));
        }
    }
    return patches;
}

Result<Command> CommandScope::finish() const {
    if (deleted_) {
        corgi::clearDeadReferences(scene_.scene());
    }
    const Places after = places();
    const Places& before = placesBefore_ ? *placesBefore_ : after;
    Command command{.name = name_,
                    .page = document_->page(),
                    .tiles = tilePatches(),
                    .moves = files_.moves,
                    .texts = files_.texts};
    for (const auto& [id, data] : before_) {
        const GameObject* object = scene_.find(id);
        ObjectPatch patch{id, {}, {}};
        if (data) {
            const Place& place = before.at(id);
            patch.before = corgi::ObjectState{place.parent, place.index, *data};
        }
        if (object) {
            const Place& place = after.at(id);
            MUTT_TRY_ASSIGN(collie::Object now, corgi::writeObject(*object));
            patch.after = corgi::ObjectState{place.parent, place.index, std::move(now)};
        }
        // An object also gets another index when a sibling comes or goes. That is not a change of its own.
        const bool same = !patch.before || !patch.after
                              ? !patch.before && !patch.after
                              : patch.before->data == patch.after->data &&
                                    (!moved_.contains(id) || *patch.before == *patch.after);
        if (!same) {
            command.objects.push_back(std::move(patch));
        }
    }
    return command;
}

Result<void> CommandScope::commit() {
    MUTT_ASSERT_MSG(open_, "the command is finished");
    if (error_) {
        Error error = *error_;
        cancel();
        return error;
    }
    if (!document_) {
        open_ = false;
        return {};
    }
    if (document_->isPrefab() && scene_.scene().roots().size() != 1) {
        cancel();
        return Error(ErrorCode::InvalidArgument, "a prefab has exactly one object at the top level");
    }
    MUTT_TRY_ASSIGN(Command command, finish());
    open_ = false;
    document_->editing_ = false;
    if (placesBefore_) {
        scene_.world().orderByTree();
    }
    if (command.changesScene() || command.changesFiles()) {
        document_->history_.add(std::move(command));
        ++document_->revision_;
    }
    return {};
}

void CommandScope::cancel() {
    if (!open_) {
        return;
    }
    open_ = false;
    if (!document_) {
        return;  // the game has moved on since
    }
    document_->editing_ = false;
    const Places before = placesBefore_ ? *placesBefore_ : places();
    std::vector<corgi::ObjectChange> changes;
    for (const auto& [id, data] : before_) {
        corgi::ObjectChange change{id, {}};
        if (data) {
            const Place& place = before.at(id);
            change.state = corgi::ObjectState{place.parent, place.index, *data};
        }
        changes.push_back(std::move(change));
    }
    if (const auto result = corgi::applyChanges(scene_.scene(), changes); !result) {
        MUTT_LOG_ERROR("shepherd", "{} could not be cancelled completely: {}", name_, result.error().text());
    }
    for (const TilePatch& patch : tilePatches()) {
        if (auto* tilemap = findTilemap(scene_, patch.object, patch.component)) {
            tilemap->restoreTiles(patch.before);
        }
    }
    if (files_.changesFiles()) {
        if (const auto result = document_->applyFiles(files_, false); !result) {
            MUTT_LOG_ERROR("shepherd", "{} could not be cancelled completely: {}", name_, result.error().text());
        }
        document_->updateInstances();
    }
    ++document_->revision_;
}

}  // namespace mutt::shepherd
