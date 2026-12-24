#pragma once

#include <cstddef>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "mutt/shepherd/document.h"

namespace mutt::shepherd {

class CommandScope;

// Changes one object as part of a command. A mistake is kept by the command, which then cannot be committed.
class ObjectEdit {
public:
    Id64 id() const { return id_; }

    // The path is "name", "active", "runWhilePaused", "persistent", or a component and its property, such as
    // "transform.position", "SpriteRenderer.tint", or "SpriteRenderer.enabled". The properties that a script declares are found under
    // "properties", such as "Script.properties.speed". Values go through the same setters as everywhere else.
    ObjectEdit& set(std::string_view path, collie::Var value);
    // The same for one of several components of a type.
    ObjectEdit& set(Id64 component, std::string_view property, collie::Var value);
    // Back to the default value.
    ObjectEdit& reset(std::string_view path);
    ObjectEdit& reset(Id64 component, std::string_view property);

    // Changes cells of a tilemap. The history then keeps only these cells, and not the whole map.
    ObjectEdit& setTiles(Id64 component, std::span<const dachshund::CellTile> cells);

    // An empty ID means the top level, and -1 the last place.
    ObjectEdit& setParent(Id64 parent, corgi::Keep keep = corgi::Keep::World, int index = -1);
    // Also adds what the component requires. Empty if it cannot be added.
    Id64 addComponent(std::string_view type);
    ObjectEdit& removeComponent(Id64 component);
    // Deletes a saved value that belongs to no property of the component any more.
    ObjectEdit& removeUnusedProperty(Id64 component, std::string_view name);
    // Together with its descendants.
    void destroy();

private:
    friend class CommandScope;
    ObjectEdit(CommandScope& scope, Id64 id) : scope_(&scope), id_(id) {}

    void change(std::string_view path, std::optional<collie::Var> value);
    void change(corgi::Component& component, std::string_view property, std::optional<collie::Var> value);
    corgi::Component* component(Id64 id) const;

    CommandScope* scope_;
    Id64 id_;
};

// One undo step while it is being made. Changes are visible at once. Without commit, they are undone at the end.
// A continuous action, such as dragging, keeps one scope and sets the same properties again and again.
class CommandScope {
public:
    CommandScope(Document& document, std::string name);
    // Tries out values in the running game. Nothing is remembered, so this cannot be undone or cancelled, and objects and
    // components cannot be created or removed.
    CommandScope(SceneObjects& running, std::string name);
    ~CommandScope();
    CommandScope(const CommandScope&) = delete;
    CommandScope& operator=(const CommandScope&) = delete;

    ObjectEdit object(Id64 id);
    // Creates objects from their entries in a scene file. Their IDs must be new.
    void insertObjects(std::span<const corgi::ObjectChange> objects);
    ObjectEdit createObject(std::string name, Id64 parent = {}, int index = -1);
    // Empty if the prefab cannot be used here.
    Id64 createInstance(const std::string& prefab, Id64 parent, Vec2 position);
    // Changes, creates, and deletes objects until they have these states.
    void change(std::span<const corgi::ObjectChange> changes);
    // Moves and changes files at once, as a part of the command. Only its moves and texts are used, and only one call is
    // possible.
    void changeFiles(Command files);
    // Makes the object an instance of a prefab that has the same content, or makes ordinary objects of an instance.
    void linkToPrefab(Id64 object, const std::string& prefab);
    void unlinkFromPrefab(Id64 instance);

    // The first mistake, if there was one.
    const std::optional<Error>& error() const { return error_; }
    // Adds the command to the history, unless nothing changed. After a mistake, it undoes everything and returns the
    // error.
    Result<void> commit();
    void cancel();

private:
    friend class ObjectEdit;

    struct Place {
        Id64 parent;
        std::size_t index;
    };
    using Places = std::unordered_map<Id64, Place>;

    // Called before an object changes.
    void touch(const corgi::GameObject& object);
    // Called before objects are created, moved, or deleted.
    void rememberPlaces();
    // Called before something is deleted, because that can empty references anywhere.
    void touchAll();
    void fail(Error error);
    // For new objects.
    void touchNew(Id64 id);
    void touchTree(const corgi::GameObject& root);
    bool refuseWhileRunning();
    Places places() const;
    std::vector<TilePatch> tilePatches() const;
    // What changed since the scope was opened.
    Result<Command> finish() const;

    SceneObjects& scene_;
    Document* document_ = nullptr;  // not for a running game
    std::string name_;
    // The data of every object that may have changed, as it was. Empty for new objects. In order of the first change.
    std::vector<std::pair<Id64, std::optional<collie::Object>>> before_;
    std::unordered_set<Id64> touched_;
    // The cells that changed before their object was touched, by object and component.
    struct Cells {
        dachshund::PlacedTile before;
        dachshund::PlacedTile after;
    };
    std::map<std::pair<Id64, Id64>, std::map<dachshund::Cell, Cells>> tiles_;
    std::unordered_set<Id64> moved_;
    std::optional<Places> placesBefore_;
    Command files_;
    bool deleted_ = false;
    bool open_ = true;
    std::optional<Error> error_;
};

}  // namespace mutt::shepherd
