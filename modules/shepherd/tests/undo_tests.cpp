#include <functional>
#include <vector>

#include "headless_editor.h"
#include "mutt/dalmatian/camera.h"
#include "mutt/dalmatian/image.h"
#include "mutt/shepherd/asset_commands.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;

namespace {

terrier::HeadlessOptions project() {
    const dalmatian::Image image{{64, 32}, std::vector<std::byte>(std::size_t{64} * 32 * 4, std::byte{255})};
    const auto png = dalmatian::encodePng(image);
    REQUIRE(png.ok());
    return {.files = {{"image.png", std::string(reinterpret_cast<const char*>(png->data()), png->size())},
                      {"some.tileset", R"({"format": "mutt.tileset", "version": 1, "texture": {"path": "res://image.png"},
                          "tileSize": [32, 32], "tiles": {"1": {"collision": "full"}}})"},
                      {"some.lua", "return {}"}}};
}

}  // namespace

TEST_CASE("seventy mixed edits are undone and redone byte for byte") {
    HeadlessEditor editor(project());
    Document& document = editor.document;
    document.create();

    // The scene, and the content of all files that the commands change.
    const auto& files = editor.engine.platform().files();
    const auto state = [&] {
        std::string text = editor.text();
        for (const char* path : {"image.png.meta", "some.tileset", "some.tileset.meta", "moved/some.tileset",
                                 "moved/some.tileset.meta"}) {
            const auto content = files.readText(newfoundland::joinPath(editor.engine.projectFolder(), path));
            text += std::string("\n") + path + ": " + (content ? *content : "none");
        }
        return text;
    };
    REQUIRE(createFolder(document, "res://", "moved").ok());
    std::vector<std::string> states{state()};
    const auto finished = [&](const std::string& name) {
        states.push_back(state());
        INFO(name);
        REQUIRE(states.back() != states[states.size() - 2]);
        REQUIRE(document.history().nextUndo()->name == name);
    };
    const auto step = [&](const std::string& name, const std::function<void(CommandScope&)>& change) {
        {
            CommandScope edit(document, name);
            change(edit);
            const auto result = edit.commit();
            INFO(name << (result ? "" : ": " + result.error().text()));
            REQUIRE(result.ok());
        }
        finished(name);
    };
    const auto asset = [&](const std::string& path, const char* type) {
        return collie::Var(collie::AssetPointer(document.world().assets().loadUntyped({{}, path}, type, "a test")));
    };

    // Ten rounds of seven edits. Together they use every kind of change and every kind of property.
    std::string tileset = "res://some.tileset";
    for (int round = 0; round < 10; ++round) {
        const std::string tag = std::to_string(round);
        step("Create " + tag, [&](CommandScope& edit) {
            auto group = edit.createObject("Group" + tag, {}, round % 2 == 0 ? 0 : -1);
            group.set("transform.position", Vec2{0.1f * static_cast<float>(round), -1.0f / 3.0f});
            auto hero = edit.createObject("Hero" + tag, group.id());
            hero.addComponent("Animator");  // with its SpriteRenderer
            hero.set("SpriteRenderer.sprite", asset("res://image.png", "Texture"));
            edit.createObject("Tail" + tag, hero.id()).addComponent("BoxCollider");
        });
        step("Change " + tag, [&](CommandScope& edit) {
            auto hero = edit.object(editor.id("Hero" + tag));
            hero.set("name", "Heroine" + tag).set("runWhilePaused", true);
            hero.set("transform.rotation", 33.3).set("transform.scale", Vec2{-1.5f, 0.7f});
            hero.set("SpriteRenderer.tint", Color{0.2f, 0.4f, 0.6f, 0.8f}).set("SpriteRenderer.region", Rect{0, 0, 8, 8});
            hero.set("SpriteRenderer.enabled", round % 2 == 0).set("SpriteRenderer.order", std::int64_t{round + 1});
            edit.object(editor.id("Tail" + tag)).set("active", false).set("BoxCollider.isTrigger", true);
            edit.object(editor.id("Camera")).set("Camera.follow", editor.reference("Heroine" + tag));
        });
        step("Move " + tag, [&](CommandScope& edit) {
            switch (round % 3) {
                case 0: edit.object(editor.id("Heroine" + tag)).setParent({}, Keep::World, 1); break;
                case 1: edit.object(editor.id("Tail" + tag)).setParent(editor.id("Camera"), Keep::Local); break;
                default:
                    // The parent goes below its own former child.
                    edit.object(editor.id("Heroine" + tag)).setParent({});
                    edit.object(editor.id("Group" + tag)).setParent(editor.id("Heroine" + tag), Keep::World, 0);
                    break;
            }
        });
        step("Components " + tag, [&](CommandScope& edit) {
            auto hero = edit.object(editor.id("Heroine" + tag));
            hero.removeComponent(editor.component("Heroine" + tag, "Animator"));
            hero.reset("SpriteRenderer.region");
            hero.addComponent("Rigidbody");
            hero.set("Rigidbody.bodyType", std::string("kinematic"));
            hero.addComponent("PolygonCollider");
            hero.set("PolygonCollider.points", collie::VarList{Vec2{0, 0}, Vec2{2, 0}, Vec2{0, 1}});
            hero.addComponent("Script");
            hero.set("Script.script", asset("res://some.lua", "Script"));
            hero.addComponent("Tilemap");
            hero.set("Tilemap.tileset", asset(tileset, "Tileset"));
        });
        step("Paint " + tag, [&](CommandScope& edit) {
            auto hero = edit.object(editor.id("Heroine" + tag));
            const Id64 tilemap = editor.component("Heroine" + tag, "Tilemap");
            hero.setTiles(tilemap, std::vector<dachshund::CellTile>{{{0, 0}, 1}, {{-40, 3}, 0}, {{round, 70}, 1}});
            hero.setTiles(tilemap, std::vector<dachshund::CellTile>{{{0, 0}, 0}, {{-40, 3}, -1}});
            if (round % 2 == 1) {
                // The rest of the command keeps the whole object.
                hero.set("Tilemap.order", std::int64_t{3});
                hero.setTiles(tilemap, std::vector<dachshund::CellTile>{{{5, 5}, 1}, {{0, 0}, 1}});
            }
        });
        if (round % 2 == 0) {
            REQUIRE(changeSettings(document, "res://image.png", [&] {
                collie::Object settings;
                settings.set("filter", round % 4 == 0 ? "linear" : "nearest");
                settings.set("pack", round % 4 == 0);
                return settings;
            }()).ok());
            finished("Change image.png");
        } else {
            const std::string folder = tileset == "res://some.tileset" ? "res://moved" : "res://";
            const auto moved = moveAssets(document, std::vector<std::string>{tileset}, folder);
            INFO((moved ? "" : moved.error().text()));
            REQUIRE(moved.ok());
            tileset = pathIn(folder, "some.tileset");
            finished("Move some.tileset");
        }
        step("Delete " + tag, [&](CommandScope& edit) {
            edit.object(editor.id(round % 2 == 0 ? "Heroine" + tag : "Group" + tag)).destroy();
        });
    }
    REQUIRE(states.size() == 71);

    for (int pass = 0; pass < 2; ++pass) {
        for (std::size_t i = states.size() - 1; i-- > 0;) {
            REQUIRE(document.undo().ok());
            INFO("undo to state " << i);
            REQUIRE(state() == states[i]);
        }
        CHECK_FALSE(document.isChanged());
        for (std::size_t i = 1; i < states.size(); ++i) {
            REQUIRE(document.redo().ok());
            INFO("redo to state " << i);
            REQUIRE(state() == states[i]);
        }
    }
    CHECK(editor.engine.log().errorCount() == 0);
}

TEST_CASE("without commit, everything is rolled back") {
    HeadlessEditor editor;
    editor.document.create();
    const Id64 a = editor.create("a");
    const Id64 b = editor.create("b");
    {
        CommandScope edit(editor.document, "Refer");
        edit.object(editor.id("Camera")).set("Camera.follow", editor.reference("b"));
        REQUIRE(edit.commit().ok());
    }
    const std::string before = editor.text();
    const std::size_t count = editor.document.history().commandCount();
    {
        CommandScope edit(editor.document, "Nothing");
        edit.object(a).set("transform.position", Vec2{1, 1}).setParent(b);
        edit.createObject("c", a).addComponent("Camera");
        edit.object(b).destroy();
        CHECK(editor.document.scene().objectCount() == 1);
    }
    CHECK(editor.text() == before);
    CHECK(editor.document.history().commandCount() == count);
}

TEST_CASE("a drag is one command") {
    HeadlessEditor editor;
    editor.document.create();
    const Id64 a = editor.create("a");
    {
        CommandScope edit(editor.document, "Move a");
        for (int i = 1; i <= 100; ++i) {
            edit.object(a).set("transform.position", Vec2{static_cast<float>(i), 0});
        }
        REQUIRE(edit.commit().ok());
    }
    CHECK(editor.find("a").transform().position() == Vec2{100, 0});
    REQUIRE(editor.document.undo().ok());
    CHECK(editor.find("a").transform().position() == Vec2{});
}

TEST_CASE("a command that changes nothing is not kept") {
    HeadlessEditor editor;
    editor.document.create();
    const Id64 a = editor.create("a");
    const std::size_t count = editor.document.history().commandCount();
    CommandScope edit(editor.document, "Nothing");
    edit.object(a).set("transform.position", Vec2{1, 1}).set("transform.position", Vec2{});
    REQUIRE(edit.commit().ok());
    CHECK(editor.document.history().commandCount() == count);
}

TEST_CASE("a mistake undoes the whole command") {
    HeadlessEditor editor;
    editor.document.create();
    const Id64 a = editor.create("a");
    const std::string before = editor.text();
    CommandScope edit(editor.document, "Wrong");
    auto object = edit.object(a);
    object.set("transform.position", Vec2{1, 1});
    SECTION("a value of the wrong type") { object.set("transform.position", std::string("left")); }
    SECTION("an unknown property") { object.set("transform.colour", 1.0); }
    SECTION("a component that is not there") { object.set("Camera.height", 1.0); }
    SECTION("an unknown component") { object.addComponent("Nope"); }
    SECTION("an unknown object") { edit.object(Id64{5}); }
    SECTION("a parent inside itself") { object.setParent(edit.createObject("b", a).id()); }
    SECTION("removing what another component needs") {
        object.addComponent("Animator");
        object.removeComponent(editor.component("a", "SpriteRenderer"));
    }
    CHECK(edit.error());
    CHECK_FALSE(edit.commit().ok());
    CHECK(editor.text() == before);
}

TEST_CASE("adding a component and what it requires is one step") {
    HeadlessEditor editor;
    editor.document.create();
    const Id64 a = editor.create("a");
    {
        CommandScope edit(editor.document, "Add Animator");
        edit.object(a).addComponent("Animator");
        REQUIRE(edit.commit().ok());
    }
    CHECK(editor.find("a").allComponents().size() == 3);
    REQUIRE(editor.document.undo().ok());
    CHECK(editor.find("a").allComponents().size() == 1);
}

TEST_CASE("undoing a deletion restores references from other objects") {
    HeadlessEditor editor;
    editor.document.create();
    const Id64 target = editor.create("Target");
    {
        CommandScope edit(editor.document, "Follow");
        edit.object(editor.id("Camera")).set("Camera.follow", editor.reference("Target"));
        REQUIRE(edit.commit().ok());
    }
    {
        CommandScope edit(editor.document, "Delete");
        edit.object(target).destroy();
        REQUIRE(edit.commit().ok());
    }
    const auto* camera = editor.find("Camera").getComponent<dalmatian::Camera>();
    CHECK_FALSE(camera->follow());
    REQUIRE(editor.document.undo().ok());
    CHECK(editor.document.world().find(camera->follow()) == editor.document.find(target));
}

TEST_CASE("undo waits until the current change is finished") {
    HeadlessEditor editor;
    editor.document.create();
    editor.create("a");
    CommandScope edit(editor.document, "Drag");
    CHECK_FALSE(editor.document.undo().ok());
    CHECK_FALSE(editor.document.redo().ok());
    CHECK(editor.document.scene().find("a"));
}
