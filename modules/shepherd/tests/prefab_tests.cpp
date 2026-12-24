#include <algorithm>
#include <catch2/generators/catch_generators.hpp>
#include <filesystem>

#include "headless_editor.h"
#include "mutt/dalmatian/sprite_renderer.h"
#include "mutt/shepherd/asset_commands.h"
#include "mutt/shepherd/object_commands.h"
#include "mutt/shepherd/play_session.h"
#include "mutt/shepherd/prefab_commands.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;
using corgi::PrefabDifference;

namespace {

terrier::HeadlessOptions withTank() {
    terrier::HeadlessOptions options;
    options.files["tank.prefab"] = R"({"format": "mutt.prefab", "version": 2, "objects": [
      {"id": "00000000000000a1", "name": "Tank", "components": [
        {"id": "00000000000000b1", "type": "SpriteRenderer", "properties": {"order": 1}}]},
      {"id": "00000000000000a2", "name": "Turret", "parent": "00000000000000a1", "components": []}]})";
    options.files["two.scene"] = R"({"format": "mutt.scene", "version": 2, "objects": [
      {"id": "0000000000000001", "name": "First", "prefab": {"asset": {"path": "res://tank.prefab"}}},
      {"id": "0000000000000002", "name": "Second", "prefab": {"asset": {"path": "res://tank.prefab"}}}]})";
    return options;
}

struct PrefabEditor : HeadlessEditor {
    PrefabEditor() : HeadlessEditor(withTank()) { ok(document.open("res://two.scene")); }

    template <class T>
    static T ok(Result<T> result) {
        INFO((result.ok() ? "" : result.error().text()));
        REQUIRE(result.ok());
        if constexpr (!std::is_void_v<T>) {
            return std::move(result).value();
        }
    }
    void set(std::string_view object, std::string_view path, collie::Var value) {
        CommandScope edit(document, "Change");
        edit.object(id(object)).set(path, std::move(value));
        ok(edit.commit());
    }
    int order(std::string_view name) const { return find(name).getComponent<dalmatian::SpriteRenderer>()->order(); }
    std::vector<PrefabDifference> differences(std::string_view name) const {
        return ok(corgi::findDifferences(find(name)));
    }
    std::string file(const std::string& name) const { return ok(document.engine().assets().readText("res://" + name)); }
};

}  // namespace

TEST_CASE("a prefab is made from an object, which becomes its instance, and undo takes both back") {
    HeadlessEditor editor;
    const Id64 hero = editor.create("Hero");
    const Id64 hat = editor.create("Hat");
    REQUIRE(moveObjects(editor.document, std::vector{hat}, hero).ok());
    REQUIRE(editor.document.saveAs("res://main.scene").ok());
    const std::string before = editor.text();

    const auto created = createPrefab(editor.document, hero, "res://prefabs");
    INFO((created.ok() ? "" : created.error().text()));
    REQUIRE(created.ok());
    CHECK(created->path == "res://prefabs/Hero.prefab");
    CHECK(created->cleared.empty());
    REQUIRE(editor.find("Hero").prefab());
    CHECK(editor.find("Hat").fileId() == hat);
    CHECK(prefabPathOf(editor.find("Hero")) == created->path);
    CHECK(corgi::findDifferences(editor.find("Hero"))->empty());
    CHECK(editor.document.isChanged());
    const std::string after = editor.text();

    REQUIRE(editor.document.undo().ok());
    CHECK(editor.text() == before);
    CHECK_FALSE(editor.document.isChanged());
    CHECK_FALSE(editor.engine.engine().assets().readText(created->path).ok());
    REQUIRE(editor.document.redo().ok());
    CHECK(editor.text() == after);
    CHECK(editor.engine.engine().assets().readText(created->path).ok());

    // Another object with the same name gets a file of its own.
    const Id64 other = editor.create("Hero");
    const auto second = createPrefab(editor.document, other, "res://prefabs");
    REQUIRE(second.ok());
    CHECK(second->path == "res://prefabs/Hero 2.prefab");
}

TEST_CASE("changing an instance changes only that one, and undo restores it") {
    PrefabEditor editor;
    const std::string before = editor.text();
    editor.set("First", "SpriteRenderer.order", 5);
    CHECK(editor.order("First") == 5);
    CHECK(editor.order("Second") == 1);
    CHECK(editor.differences("First").size() == 1);
    REQUIRE(editor.document.undo().ok());
    CHECK(editor.text() == before);
}

TEST_CASE("a value is reverted to that of the prefab, or applied to it, with undo at every step") {
    PrefabEditor editor;
    editor.set("First", "SpriteRenderer.order", 5);
    editor.set("Second", "active", false);
    const std::string changed = editor.text();
    const std::string prefab = editor.file("tank.prefab");

    PrefabEditor::ok(revertToPrefab(editor.document, editor.id("First"), editor.differences("First")));
    CHECK(editor.order("First") == 1);
    const std::string reverted = editor.text();
    REQUIRE(editor.document.undo().ok());
    CHECK(editor.text() == changed);

    const auto refused =
        PrefabEditor::ok(applyToPrefab(editor.document, editor.id("First"), editor.differences("First")));
    CHECK(refused.empty());
    CHECK(editor.order("First") == 5);
    CHECK(editor.order("Second") == 5);
    CHECK_FALSE(editor.find("Second").active());
    CHECK(editor.differences("First").empty());
    CHECK(editor.differences("Second").size() == 1);
    CHECK(editor.document.history().nextUndo()->name == "Apply order to tank.prefab");
    const std::string applied = editor.text();
    const std::string newPrefab = editor.file("tank.prefab");
    CHECK(newPrefab != prefab);

    REQUIRE(editor.document.undo().ok());
    CHECK(editor.text() == changed);
    CHECK(editor.file("tank.prefab") == prefab);
    CHECK(editor.order("Second") == 1);
    REQUIRE(editor.document.redo().ok());
    CHECK(editor.text() == applied);
    CHECK(editor.file("tank.prefab") == newPrefab);
    CHECK(editor.order("Second") == 5);
}

TEST_CASE("an object that was added to an instance is applied to the prefab") {
    PrefabEditor editor;
    const Id64 flag = PrefabEditor::ok(createObject(editor.document, "Flag", editor.id("Turret")));
    const std::string before = editor.text();
    PrefabEditor::ok(applyToPrefab(editor.document, editor.id("First"), editor.differences("First")));
    CHECK(editor.document.find(flag));
    REQUIRE(editor.find("Second").findChild("Flag"));
    REQUIRE(editor.document.undo().ok());
    CHECK(editor.text() == before);
    CHECK_FALSE(editor.find("Second").findChild("Flag"));
    CHECK(editor.document.find(flag));
}

TEST_CASE("unlinking an instance makes it independent of the prefab") {
    PrefabEditor editor;
    const std::string before = editor.text();
    PrefabEditor::ok(unlinkPrefab(editor.document, editor.id("First")));
    CHECK_FALSE(editor.find("First").prefab());
    editor.set("Second", "SpriteRenderer.order", 7);
    PrefabEditor::ok(applyToPrefab(editor.document, editor.id("Second"), editor.differences("Second")));
    CHECK(editor.order("First") == 1);
    for (int i = 0; i < 3; ++i) {
        REQUIRE(editor.document.undo().ok());
    }
    CHECK(editor.text() == before);
}

TEST_CASE("a placed prefab is an instance") {
    PrefabEditor editor;
    const std::vector<std::string> paths{"res://tank.prefab"};
    CHECK(canBePlaced(editor.document, paths.front()));
    const auto placed = PrefabEditor::ok(placeAssets(editor.document, paths, {3, 4}));
    REQUIRE(placed.size() == 1);
    CHECK(editor.document.find(placed.front())->prefab());
    CHECK(editor.document.find(placed.front())->transform().position() == Vec2{3, 4});
    const std::string after = editor.text();
    REQUIRE(editor.document.undo().ok());
    CHECK_FALSE(editor.document.find(placed.front()));
    REQUIRE(editor.document.redo().ok());
    CHECK(editor.text() == after);
}

TEST_CASE("a prefab is edited in place of the scene, which keeps its unsaved changes") {
    PrefabEditor editor;
    editor.set("Second", "active", false);
    const std::string scene = editor.text();
    PrefabEditor::ok(editor.document.openPrefab("res://tank.prefab"));
    CHECK(editor.document.isPrefab());
    CHECK(editor.document.path() == "res://tank.prefab");
    CHECK_FALSE(editor.document.isChanged());
    CHECK(editor.document.unsavedPaths() == std::vector<std::string>{"res://two.scene"});
    CHECK(*editor.document.sceneText() == scene);

    editor.set("Tank", "SpriteRenderer.order", 9);
    CHECK(editor.document.isChanged());
    PrefabEditor::ok(editor.document.save());
    CHECK_FALSE(editor.document.isChanged());
    PrefabEditor::ok(editor.document.closePrefab());
    CHECK(editor.document.path() == "res://two.scene");
    CHECK(editor.document.isChanged());
    CHECK(editor.order("First") == 9);
    CHECK(editor.order("Second") == 9);
    CHECK_FALSE(editor.find("Second").active());
}

TEST_CASE("undo goes back to the file that a change was made in") {
    PrefabEditor editor;
    editor.set("First", "SpriteRenderer.order", 5);
    PrefabEditor::ok(editor.document.openPrefab("res://tank.prefab"));
    editor.set("Turret", "active", false);
    PrefabEditor::ok(editor.document.save());
    PrefabEditor::ok(editor.document.closePrefab());
    editor.set("Second", "SpriteRenderer.order", 6);

    REQUIRE(editor.document.undo().ok());
    CHECK_FALSE(editor.document.isPrefab());
    CHECK(editor.order("Second") == 1);
    REQUIRE(editor.document.undo().ok());
    CHECK(editor.document.isPrefab());
    CHECK(editor.find("Turret").active());
    CHECK(editor.document.isChanged());
    REQUIRE(editor.document.undo().ok());
    CHECK_FALSE(editor.document.isPrefab());
    CHECK(editor.order("First") == 1);
    // The instance follows the saved prefab, and undo did not make a difference out of that.
    CHECK(editor.differences("First").empty());
    CHECK(editor.document.unsavedPaths().size() == 1);

    for (int i = 0; i < 3; ++i) {
        REQUIRE(editor.document.redo().ok());
    }
    CHECK_FALSE(editor.document.isPrefab());
    CHECK(editor.order("First") == 5);
    CHECK(editor.order("Second") == 6);
    CHECK(editor.document.unsavedPaths() == std::vector<std::string>{"res://two.scene"});
}

TEST_CASE("undoing the deletion of an instance uses the current prefab and keeps its own values") {
    PrefabEditor editor;
    editor.set("First", "SpriteRenderer.order", 5);
    PrefabEditor::ok(deleteObjects(editor.document, std::vector{editor.id("First")}));
    PrefabEditor::ok(editor.document.openPrefab("res://tank.prefab"));
    editor.set("Turret", "name", "Gun");
    PrefabEditor::ok(editor.document.save());
    REQUIRE(editor.document.undo().ok());
    PrefabEditor::ok(editor.document.closePrefab());
    REQUIRE(editor.document.undo().ok());
    CHECK(editor.order("First") == 5);
    CHECK(editor.find("First").findChild("Gun"));
    CHECK(editor.differences("First").size() == 1);
}

TEST_CASE("discarding a prefab goes back to its file and drops only its own commands") {
    PrefabEditor editor;
    editor.set("First", "SpriteRenderer.order", 5);
    PrefabEditor::ok(editor.document.openPrefab("res://tank.prefab"));
    editor.set("Turret", "active", false);
    PrefabEditor::ok(editor.document.discardPrefab());
    CHECK(editor.find("Turret").active());
    CHECK_FALSE(editor.document.isChanged());
    CHECK(editor.document.history().commandCount() == 1);
    REQUIRE(editor.document.undo().ok());
    CHECK_FALSE(editor.document.isPrefab());
    CHECK(editor.order("First") == 1);
}

TEST_CASE("a prefab that another program changed cannot get its old commands back") {
    PrefabEditor editor;
    PrefabEditor::ok(editor.document.openPrefab("res://tank.prefab"));
    editor.set("Turret", "active", false);
    PrefabEditor::ok(editor.document.save());
    PrefabEditor::ok(editor.document.closePrefab());
    const labrador::AssetManager& assets = editor.document.engine().assets();
    std::string text = editor.file("tank.prefab");
    text.replace(text.find("\"Turret\""), 8, "\"Cannon\"");
    // The same size and time as before, as after two changes in quick succession.
    const std::filesystem::path path = assets.folders().project + "/tank.prefab";
    const auto time = std::filesystem::last_write_time(path);
    REQUIRE(assets.files().writeAtomic(path.generic_string(), std::string_view(text)).ok());
    std::filesystem::last_write_time(path, time);
    CHECK_FALSE(editor.document.undo().ok());
    CHECK(editor.document.isPrefab());
    CHECK(editor.document.scene().find("Cannon"));
    CHECK(editor.document.history().commandCount() == 0);
}

TEST_CASE("a prefab keeps one root and no instances") {
    PrefabEditor editor;
    PrefabEditor::ok(editor.document.openPrefab("res://tank.prefab"));
    const std::string before = editor.text();
    // New objects go under the root.
    const Id64 child = PrefabEditor::ok(createObject(editor.document, "Child"));
    CHECK(editor.document.find(child)->parent() == &editor.find("Tank"));
    CHECK_FALSE(moveObjects(editor.document, std::vector{child}, {}).ok());
    CHECK(editor.document.find(child)->parent() == &editor.find("Tank"));
    CHECK_FALSE(deleteObjects(editor.document, std::vector{editor.id("Tank")}).ok());
    const auto copies = PrefabEditor::ok(duplicateObjects(editor.document, std::vector{editor.id("Tank")}));
    CHECK(editor.document.find(copies.front())->parent() == &editor.find("Tank"));
    CHECK_FALSE(placeAssets(editor.document, std::vector<std::string>{"res://tank.prefab"}, {}).ok());
    REQUIRE(editor.document.undo().ok());
    REQUIRE(editor.document.undo().ok());
    CHECK(editor.text() == before);
}

TEST_CASE("playing starts the scene while a prefab is open") {
    PrefabEditor editor;
    PrefabEditor::ok(editor.document.openPrefab("res://tank.prefab"));
    const auto game = PrefabEditor::ok(PlaySession::playScene(editor.engine.engine(), editor.document));
    CHECK(game->scene().find("Second"));
}

TEST_CASE("moving a prefab keeps its instances and the open prefab") {
    PrefabEditor editor;
    PrefabEditor::ok(editor.document.save());
    PrefabEditor::ok(editor.document.openPrefab("res://tank.prefab"));
    editor.set("Turret", "active", false);
    PrefabEditor::ok(renameAsset(editor.document, "res://tank.prefab", "panzer"));
    CHECK(editor.document.path() == "res://panzer.prefab");
    PrefabEditor::ok(editor.document.save());
    PrefabEditor::ok(editor.document.closePrefab());
    CHECK_FALSE(editor.find("First").findChild("Turret")->active());
    CHECK(prefabPathOf(editor.find("First")) == "res://panzer.prefab");
    CHECK_FALSE(deleteAssets(editor.document, std::vector<std::string>{"res://two.scene"}).ok());
}

namespace {

// A prefab with two tanks, one of which it changes, and two instances of it.
struct NestedEditor : HeadlessEditor {
    static terrier::HeadlessOptions files() {
        terrier::HeadlessOptions options = withTank();
        options.files["squad.prefab"] = R"({"format": "mutt.prefab", "version": 2, "objects": [
          {"id": "00000000000000c1", "name": "Squad", "components": []},
          {"id": "00000000000000c2", "name": "Leader", "parent": "00000000000000c1",
           "prefab": {"asset": {"path": "res://tank.prefab"}}},
          {"id": "00000000000000c3", "name": "Follower", "parent": "00000000000000c1",
           "prefab": {"asset": {"path": "res://tank.prefab"}}}]})";
        options.files["squads.scene"] = R"({"format": "mutt.scene", "version": 2, "objects": [
          {"id": "0000000000000001", "name": "First", "prefab": {"asset": {"path": "res://squad.prefab"}}},
          {"id": "0000000000000002", "name": "Second", "prefab": {"asset": {"path": "res://squad.prefab"}}}]})";
        return options;
    }
    NestedEditor() : HeadlessEditor(files()) { PrefabEditor::ok(document.open("res://squads.scene")); }

    GameObject& tank(std::string_view squad, std::string_view name) const {
        GameObject* object = find(squad).findChild(name);
        REQUIRE(object);
        return *object;
    }
    int order(std::string_view squad, std::string_view name) const {
        return tank(squad, name).getComponent<dalmatian::SpriteRenderer>()->order();
    }
    std::string file(const std::string& name) const {
        return PrefabEditor::ok(document.engine().assets().readText("res://" + name));
    }
};

}  // namespace

TEST_CASE("a change inside a nested prefab is applied to the prefab of each level, with undo at every step") {
    NestedEditor editor;
    CommandScope edit(editor.document, "Change");
    edit.object(editor.tank("First", "Leader").fileId()).set("SpriteRenderer.order", 5);
    PrefabEditor::ok(edit.commit());
    const std::string changed = editor.text();
    const std::string tank = editor.file("tank.prefab");
    const std::string squad = editor.file("squad.prefab");
    const auto differences = PrefabEditor::ok(corgi::findDifferences(editor.find("First")));
    REQUIRE(differences.size() == 1);
    CHECK(prefabPathsOf(editor.find("First"), differences.front()) ==
          std::vector<std::string>{"res://squad.prefab", "res://tank.prefab"});
    const std::size_t level = GENERATE(0u, 1u);

    CHECK(PrefabEditor::ok(applyToPrefab(editor.document, editor.id("First"), differences, level)).empty());

    CHECK(editor.order("First", "Leader") == 5);
    CHECK(editor.order("Second", "Leader") == 5);
    CHECK(editor.order("Second", "Follower") == (level == 0 ? 1 : 5));
    CHECK((editor.file("squad.prefab") == squad) == (level == 1));
    CHECK((editor.file("tank.prefab") == tank) == (level == 0));
    const std::string applied = editor.text();

    REQUIRE(editor.document.undo().ok());
    CHECK(editor.text() == changed);
    CHECK(editor.file("tank.prefab") == tank);
    CHECK(editor.file("squad.prefab") == squad);
    CHECK(editor.order("Second", "Leader") == 1);
    REQUIRE(editor.document.redo().ok());
    CHECK(editor.text() == applied);
    CHECK(editor.order("Second", "Leader") == 5);
}

TEST_CASE("prefabs are placed, pasted, and made inside a prefab, but never in a circle") {
    NestedEditor editor;
    const std::string copied = PrefabEditor::ok(copyObjects(editor.document, std::vector{editor.id("First")}));
    const auto tank =
        PrefabEditor::ok(placeAssets(editor.document, std::vector<std::string>{"res://tank.prefab"}, {}));
    const std::string copiedTank = PrefabEditor::ok(copyObjects(editor.document, tank));
    PrefabEditor::ok(editor.document.saveAs("res://squads.scene"));
    PrefabEditor::ok(editor.document.openPrefab("res://squad.prefab"));

    const auto placed =
        PrefabEditor::ok(placeAssets(editor.document, std::vector<std::string>{"res://tank.prefab"}, {3, 0}));
    CHECK(editor.document.find(placed.front())->prefab());
    const auto pasted = PrefabEditor::ok(pasteObjects(editor.document, copiedTank));
    CHECK(editor.document.find(pasted.front())->prefab());
    const Id64 flag = PrefabEditor::ok(createObject(editor.document, "Flag"));
    CHECK(PrefabEditor::ok(createPrefab(editor.document, flag, "res://")).path == "res://Flag.prefab");
    const std::string text = editor.text();

    CHECK_FALSE(placeAssets(editor.document, std::vector<std::string>{"res://squad.prefab"}, {}).ok());
    CHECK_FALSE(pasteObjects(editor.document, copied).ok());
    CHECK(editor.text() == text);

    PrefabEditor::ok(editor.document.save());
    PrefabEditor::ok(editor.document.closePrefab());
    CHECK(editor.find("Second").children().size() == 5);

    PrefabEditor::ok(editor.document.openPrefab("res://tank.prefab"));
    CHECK_FALSE(placeAssets(editor.document, std::vector<std::string>{"res://squad.prefab"}, {}).ok());
}
