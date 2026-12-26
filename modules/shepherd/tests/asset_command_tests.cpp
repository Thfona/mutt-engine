#include "mutt/shepherd/asset_commands.h"
#include "mutt/shepherd/project_settings.h"

#include <filesystem>

#include "headless_editor.h"
#include "mutt/dalmatian/sprite_renderer.h"
#include "mutt/dalmatian/texture.h"
#include "mutt/shepherd/object_commands.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;
using Paths = std::vector<std::string>;

namespace {

constexpr const char* mainScene = "res://main.scene";

struct EditedProject : HeadlessEditor {
    explicit EditedProject(std::map<std::string, std::string> files = {})
        : HeadlessEditor({.files = [&] {
              files.emplace("square.png", whiteSquare());
              return std::move(files);
          }()}) {}

    const newfoundland::FileSystem& files() { return engine.platform().files(); }
    std::string full(const std::string& path) { return newfoundland::joinPath(engine.projectFolder(), path); }
    bool has(const std::string& path) { return files().isFile(full(path)); }
    std::string read(const std::string& path) { return files().readText(full(path)).value(); }
    void write(const std::string& path, std::string_view text) {
        REQUIRE(files().writeAtomic(full(path), text).ok());
    }
    Id128 assetId(const std::string& path) {
        const auto* entry = document.engine().assets().index().find(path);
        REQUIRE(entry);
        return entry->id;
    }
    // A saved scene with an object that shows the square.
    void saveSceneWithSprite() {
        createSprite("Hero", {});
        REQUIRE(document.saveAs(mainScene).ok());
        document.engine().assets().refresh();
    }
    const dalmatian::SpriteRenderer& sprite() { return *find("Hero").getComponent<dalmatian::SpriteRenderer>(); }
    std::size_t errors() { return engine.log().errorCount(); }
};

}  // namespace

TEST_CASE("moving an asset keeps references working, and can be undone") {
    EditedProject project;
    project.saveSceneWithSprite();
    const Id128 id = project.assetId("res://square.png");
    REQUIRE(createFolder(project.document, "res://", "art").ok());

    REQUIRE(moveAssets(project.document, Paths{"res://square.png"}, "res://art").ok());
    CHECK(project.has("art/square.png"));
    CHECK(project.has("art/square.png.meta"));
    CHECK_FALSE(project.has("square.png"));
    CHECK_FALSE(project.has("square.png.meta"));
    CHECK(project.assetId("res://art/square.png") == id);
    CHECK(project.sprite().sprite().path() == "res://art/square.png");
    CHECK_FALSE(project.document.isChanged());

    // The scene file still has the old path, but finds the image by its ID.
    REQUIRE(project.document.reload().ok());
    CHECK(project.sprite().sprite().path() == "res://art/square.png");
    CHECK(project.sprite().sprite()->size() == dalmatian::PixelSize{32, 32});
    CHECK(project.errors() == 0);
}

TEST_CASE("undo and redo move files back and forth") {
    EditedProject project;
    REQUIRE(createFolder(project.document, "res://", "art").ok());
    REQUIRE(moveAssets(project.document, Paths{"res://square.png"}, "res://art").ok());
    CHECK(project.document.history().nextUndo()->name == "Move square.png");
    REQUIRE(project.document.undo().ok());
    CHECK(project.has("square.png"));
    CHECK(project.has("square.png.meta"));
    REQUIRE(project.document.undo().ok());
    CHECK_FALSE(project.files().isFolder(project.full("art")));
    REQUIRE(project.document.redo().ok());
    REQUIRE(project.document.redo().ok());
    CHECK(project.has("art/square.png"));
}

TEST_CASE("files that name an asset by its path only are updated when it moves") {
    const std::string tileset =
        "{ \"format\": \"mutt.tileset\", \"version\": 1,\n"
        "  \"texture\": { \"path\": \"res://square.png\" },   \"tileSize\": [16, 16] }\n";
    EditedProject project({{"tiles.tileset", tileset},
                     {"code.lua", "local image = \"res://square.png\"\nreturn {}\n"},
                     {"other.lua", "local image = \"res://square.png.old\"\nreturn {}\n"}});
    const auto scripts = renameAsset(project.document, "res://square.png", "block");
    REQUIRE(scripts.ok());
    CHECK(*scripts == Paths{"res://code.lua"});
    CHECK(project.read("tiles.tileset").find("\"path\": \"res://block.png\" },   \"tileSize\"") != std::string::npos);
    REQUIRE(project.document.undo().ok());
    CHECK(project.read("tiles.tileset") == tileset);
}

TEST_CASE("a scene that names an asset by its path only is updated in the editor as well") {
    EditedProject project({{"main.scene", R"({"format": "mutt.scene", "version": 1, "objects": [
        {"id": "0000000000000001", "name": "Hero", "components": [
            {"id": "0000000000000002", "type": "Script", "properties": {"script": {"path": "res://old.lua"}}}]}]})"},
                           {"old.lua", "return {}"}});
    REQUIRE(project.document.open(mainScene).ok());
    const auto script = [&](const char* path) {
        INFO(path);
        CHECK(project.document.sceneText()->find(path) != std::string::npos);
        CHECK(project.read("main.scene").find(path) != std::string::npos);
        CHECK_FALSE(project.document.isChanged());
        CHECK_FALSE(project.document.isChangedOnDisk());
    };
    SECTION("when the asset is renamed") {
        REQUIRE(renameAsset(project.document, "res://old.lua", "new").ok());
        script("res://new.lua");
        REQUIRE(project.document.undo().ok());
        script("res://old.lua");
    }
    SECTION("when the scene itself moves at the same time") {
        REQUIRE(createFolder(project.document, "res://", "all").ok());
        REQUIRE(moveAssets(project.document, Paths{mainScene, "res://old.lua"}, "res://all").ok());
        CHECK(project.document.path() == "res://all/main.scene");
        CHECK(project.document.sceneText()->find("res://all/old.lua") != std::string::npos);
        CHECK_FALSE(project.document.isChangedOnDisk());
        REQUIRE(project.document.undo().ok());
        script("res://old.lua");
    }
    SECTION("but not while it has unsaved changes, which would be lost") {
        CommandScope edit(project.document, "Rename");
        edit.object(project.id("Hero")).set("name", collie::Var(std::string("Dog")));
        REQUIRE(edit.commit().ok());
        CHECK_FALSE(renameAsset(project.document, "res://old.lua", "new").ok());
        CHECK(project.has("old.lua"));
        CHECK(project.document.sceneText()->find("Dog") != std::string::npos);
    }
}

TEST_CASE("materials and shaders count as users, and follow their assets") {
    EditedProject project(
        {{"fx/flash.hlsl", "#include \"mutt/sprite.hlsli\"\n#include \"noise.hlsli\"\n"
                           "float4 shade(Sprite sprite) { return sprite.tint * noise(); }\n"},
         {"fx/noise.hlsli", "float noise() { return 1; }\n"},
         {"flash.material", R"({"format": "mutt.material", "version": 1, "shader": {"path": "res://fx/flash.hlsl"}})"}});
    CHECK(findUses(project.document, Paths{"res://fx/flash.hlsl"}) == Paths{"res://flash.material"});
    CHECK(findUses(project.document, Paths{"res://fx/noise.hlsli"}) == Paths{"res://fx/flash.hlsl"});

    // Together they still find each other.
    CHECK(renameAsset(project.document, "res://fx", "effects").value().empty());
    CHECK(project.read("flash.material").find("res://effects/flash.hlsl") != std::string::npos);
    CHECK(findMissing(project.document).empty());

    CHECK(renameAsset(project.document, "res://effects/noise.hlsli", "grain").value() == Paths{"res://effects/flash.hlsl"});
    REQUIRE(project.document.undo().ok());
    CHECK(moveAssets(project.document, Paths{"res://effects/flash.hlsl"}, "res://").value() == Paths{"res://flash.hlsl"});
}

TEST_CASE("the open scene and the first scene of the project follow their files") {
    EditedProject project;
    REQUIRE(createFolder(project.document, "res://", "scenes").ok());
    const auto scene = createScene(project.document, "res://scenes", "start");
    REQUIRE(scene.ok());
    CHECK(*scene == "res://scenes/start.scene");
    REQUIRE(project.document.open(*scene).ok());
    project.write("project.mutt",
                  R"({"format": "mutt.project", "version": 1, "name": "G", "startScene": "res://scenes/start.scene"})");
    REQUIRE(project.document.engine()
                .setProject(loadProject(project.files(), project.engine.projectFolder()).value())
                .ok());

    REQUIRE(renameAsset(project.document, "res://scenes", "levels").ok());
    CHECK(project.document.path() == "res://levels/start.scene");
    CHECK(project.document.engine().project().startScene == "res://levels/start.scene");
    CHECK_FALSE(project.document.isChangedOnDisk());
    REQUIRE(project.document.undo().ok());
    CHECK(project.document.path() == "res://scenes/start.scene");
    CHECK(project.document.engine().project().startScene == "res://scenes/start.scene");
}

TEST_CASE("deleting moves an asset to the trash, and undo brings it back with its settings") {
    EditedProject project;
    project.saveSceneWithSprite();
    const Id128 id = project.assetId("res://square.png");
    REQUIRE(deleteAssets(project.document, Paths{"res://square.png"}).ok());
    CHECK_FALSE(project.has("square.png"));
    CHECK_FALSE(project.has("square.png.meta"));
    CHECK_FALSE(project.sprite().sprite().slot()->isLoaded());

    REQUIRE(project.document.undo().ok());
    CHECK(project.assetId("res://square.png") == id);
    CHECK(project.sprite().sprite().slot()->isLoaded());
    CHECK(project.sprite().sprite()->size() == dalmatian::PixelSize{32, 32});
}

TEST_CASE("the open scene cannot be deleted") {
    EditedProject project;
    REQUIRE(createFolder(project.document, "res://", "scenes").ok());
    REQUIRE(createScene(project.document, "res://scenes", "a").ok());
    REQUIRE(project.document.open("res://scenes/a.scene").ok());
    CHECK_FALSE(deleteAssets(project.document, Paths{"res://scenes/a.scene"}).ok());
    CHECK_FALSE(deleteAssets(project.document, Paths{"res://scenes"}).ok());
    CHECK(project.has("scenes/a.scene"));
}

TEST_CASE("undoing the creation of a script keeps what was written into it") {
    EditedProject project;
    const auto script = createScript(project.document, "res://", "big_dog");
    REQUIRE(script.ok());
    CHECK(project.read("big_dog.lua").find("function BigDog:OnStart()") != std::string::npos);
    const Id128 id = project.assetId(*script);
    project.write("big_dog.lua", "return { mine = true }\n");
    REQUIRE(project.document.undo().ok());
    CHECK_FALSE(project.has("big_dog.lua"));
    REQUIRE(project.document.redo().ok());
    CHECK(project.read("big_dog.lua") == "return { mine = true }\n");
    CHECK(project.assetId(*script) == id);
}

TEST_CASE("new assets of every kind load without problems") {
    EditedProject project;
    const auto tileset = createTileset(project.document, "res://", "ground", "res://square.png", {16, 8});
    const auto clip = createClip(project.document, "res://", "walk", "res://square.png", {16, 16});
    const auto scene = createScene(project.document, "res://", "level");
    const auto script = createScript(project.document, "res://", "1");
    REQUIRE((tileset.ok() && clip.ok() && scene.ok() && script.ok()));
    auto& assets = project.document.engine().assets();
    CHECK(assets.loadUntyped({{}, *tileset}, "Tileset", "a test")->isLoaded());
    CHECK(assets.loadUntyped({{}, *clip}, assets.typeOf(*clip), "a test")->isLoaded());
    CHECK(assets.loadUntyped({{}, *script}, "Script", "a test")->isLoaded());
    CHECK(project.document.open(*scene).ok());
    CHECK(project.errors() == 0);

    CHECK_FALSE(createTileset(project.document, "res://", "x", "res://missing.png", {16, 16}).ok());
    CHECK_FALSE(createTileset(project.document, "res://", "x", "res://square.png", {64, 16}).ok());
    CHECK_FALSE(createClip(project.document, "res://", "x", "res://square.png", {0, 16}).ok());
    CHECK(createScript(project.document, "res://", "1").error().code() == ErrorCode::AlreadyExists);
}

TEST_CASE("names that some systems do not allow are refused") {
    for (const char* name : {"", ".hidden", "a/b", "a\\b", "what?", "con", "Nul.lua", "end.", " a", "a.png.meta"}) {
        CAPTURE(name);
        CHECK_FALSE(checkFileName(name).ok());
    }
    for (const char* name : {"hero.png", "my level.scene", "console.lua", "a.b.lua"}) {
        CAPTURE(name);
        CHECK(checkFileName(name).ok());
    }
}

TEST_CASE("uses are found by ID, by path, and in code") {
    EditedProject project({{"code.lua", "local other = require('lib.util')\nreturn {}\n"},
                     {"lib/util.lua", "return {}\n"},
                     {"tiles.tileset", R"({"format": "mutt.tileset", "version": 1, "tileSize": [16, 16],
                                          "texture": {"path": "res://square.png"}})"}});
    project.saveSceneWithSprite();
    CHECK(findUses(project.document, Paths{"res://square.png"}) == Paths{mainScene, "res://tiles.tileset"});
    CHECK(findUses(project.document, Paths{"res://lib"}) == Paths{"res://code.lua"});
    CHECK(findUses(project.document, Paths{"res://code.lua"}).empty());

    // The open scene counts as it is now, and not as it was saved.
    CommandScope edit(project.document, "Remove");
    edit.object(project.id("Hero")).destroy();
    REQUIRE(edit.commit().ok());
    CHECK(findUses(project.document, Paths{"res://square.png"}) == Paths{"res://tiles.tileset"});
}

TEST_CASE("references that lead nowhere are listed with the files that contain them") {
    const std::map<std::string, std::string> files{
        {"tiles.tileset", R"({"format": "mutt.tileset", "version": 1, "tileSize": [16, 16],
                              "texture": {"path": "res://gone.png"}})"}};
    EditedProject project(files);
    project.saveSceneWithSprite();
    CHECK(findMissing(project.document) == std::vector<MissingAsset>{{"res://gone.png", "res://tiles.tileset"}});
    std::filesystem::remove(project.full("square.png"));
    std::filesystem::remove(project.full("square.png.meta"));
    project.document.engine().assets().refresh();
    CHECK(findMissing(project.document) == std::vector<MissingAsset>{{"res://square.png", mainScene},
                                                                     {"res://gone.png", "res://tiles.tileset"}});
    CHECK(findUses(project.document, Paths{"res://square.png"}) == Paths{mainScene});
}

TEST_CASE("fonts that the project file and other fonts name are found, and followed when they move") {
    EditedProject project;
    const std::string font = project.files().readText(MUTT_ENGINE_FONT).value();
    project.write("title.ttf", font);
    project.write("other.ttf", font);
    project.document.engine().assets().refresh();
    const std::string id = project.assetId("res://other.ttf").toString();
    const collie::Value settings =
        collie::parse(R"({"fallbacks": [{"$asset": ")" + id + R"(", "path": "res://other.ttf"}]})").value();
    REQUIRE(changeSettings(project.document, "res://title.ttf", *settings.asObject()).ok());
    const collie::Value rendering = collie::parse(R"({"defaultFont": {"path": "res://title.ttf"}})").value();
    REQUIRE(changeSection(project.document, "Change Rendering", "rendering", *rendering.asObject()).ok());

    CHECK(findUses(project.document, Paths{"res://title.ttf"}) == Paths{"res://project.mutt"});
    CHECK(findUses(project.document, Paths{"res://other.ttf"}) == Paths{"res://title.ttf"});
    CHECK(findMissing(project.document).empty());

    REQUIRE(renameAsset(project.document, "res://title.ttf", "headline").ok());
    CHECK(findMissing(project.document).empty());
    CHECK(project.read("project.mutt").find("res://headline.ttf") != std::string::npos);

    REQUIRE(deleteAssets(project.document, Paths{"res://other.ttf"}).ok());
    CHECK(findMissing(project.document) == std::vector<MissingAsset>{{"res://other.ttf", "res://headline.ttf"}});
}

TEST_CASE("assets are placed in the scene as the objects that show them") {
    EditedProject project;
    REQUIRE(createTileset(project.document, "res://", "ground", "res://square.png", {16, 16}).ok());
    REQUIRE(createClip(project.document, "res://", "walk", "res://square.png", {16, 16}).ok());
    REQUIRE(createScript(project.document, "res://", "code").ok());
    const auto placed = placeAssets(
        project.document, Paths{"res://square.png", "res://walk.anim", "res://ground.tileset", "res://code.lua"}, {3, 4});
    REQUIRE(placed.ok());
    CHECK(placed->size() == 3);
    CHECK(project.find("square").transform().position() == Vec2{3, 4});
    CHECK(project.component("square", "SpriteRenderer"));
    CHECK(project.component("walk", "Animator"));
    CHECK(project.component("ground", "Tilemap"));
    CHECK(project.text().find("res://walk.anim") != std::string::npos);
    CHECK(project.document.history().commandCount() == 4);
    CHECK(project.errors() == 0);
}

TEST_CASE("files from outside are copied under a free name, and unknown kinds are left out") {
    EditedProject project;
    const auto outside = std::filesystem::temp_directory_path() / ("mutt-outside-" + Id64::random().toString());
    std::filesystem::create_directories(outside / "pack");
    const auto path = [&](const char* name) { return (outside / name).generic_string(); };
    REQUIRE(project.files().writeAtomic(path("square.png"), std::string_view(whiteSquare())).ok());
    REQUIRE(project.files().writeAtomic(path("pack/deep.png"), std::string_view(whiteSquare())).ok());
    REQUIRE(project.files().writeAtomic(path("notes.doc"), std::string_view("x")).ok());

    const auto imported =
        importFiles(project.document, Paths{path("square.png"), path("pack"), path("notes.doc")}, "res://");
    REQUIRE(imported.ok());
    CHECK(imported->paths == Paths{"res://square 2.png", "res://pack"});
    CHECK(imported->skipped == Paths{"notes.doc"});
    CHECK(project.assetId("res://pack/deep.png"));
    CHECK(project.assetId("res://square 2.png") != project.assetId("res://square.png"));
    REQUIRE(project.document.undo().ok());
    CHECK_FALSE(project.has("square 2.png"));
    CHECK(project.files().isFile(path("square.png")));
    std::filesystem::remove_all(outside);
}

TEST_CASE("import settings are saved at once, applied, and undone") {
    EditedProject project;
    project.saveSceneWithSprite();
    const std::string before = project.read("square.png.meta");
    const auto version = project.sprite().sprite().version();
    collie::Object settings;
    settings.set("filter", "linear");
    REQUIRE(changeSettings(project.document, "res://square.png", settings).ok());
    CHECK(project.read("square.png.meta").find("\"linear\"") != std::string::npos);
    CHECK(project.sprite().sprite().version() == version + 1);
    CHECK_FALSE(project.document.isChanged());
    REQUIRE(project.document.undo().ok());
    CHECK(project.read("square.png.meta") == before);
    CHECK(project.sprite().sprite().version() == version + 2);
}

TEST_CASE("a step that other programs made impossible is forgotten, and nothing is lost") {
    EditedProject project;
    REQUIRE(createFolder(project.document, "res://", "art").ok());
    REQUIRE(moveAssets(project.document, Paths{"res://square.png"}, "res://art").ok());
    project.write("square.png", "another file");
    CHECK_FALSE(project.document.undo().ok());
    CHECK(project.read("square.png") == "another file");
    CHECK(project.has("art/square.png"));
    CHECK(project.document.history().nextUndo()->name == "Create art");

    collie::Object settings;
    settings.set("filter", "linear");
    REQUIRE(changeSettings(project.document, "res://art/square.png", settings).ok());
    const std::string changed = project.read("art/square.png.meta") + "\n";
    project.write("art/square.png.meta", changed);
    CHECK_FALSE(project.document.undo().ok());
    CHECK(project.read("art/square.png.meta") == changed);
}

TEST_CASE("a move that fails halfway changes nothing") {
    EditedProject project({{"a.lua", "return {}\n"}, {"art/a.lua", "return {}\n"}});
    CHECK_FALSE(moveAssets(project.document, Paths{"res://square.png", "res://a.lua"}, "res://art").ok());
    CHECK(project.has("square.png"));
    CHECK(project.has("square.png.meta"));
    CHECK_FALSE(project.has("art/square.png"));
    CHECK(project.document.history().nextUndo() == nullptr);
    CHECK_FALSE(moveAssets(project.document, Paths{"res://art"}, "res://art").ok());
}

TEST_CASE("the trash forgets files after 30 days") {
    EditedProject project;
    constexpr std::int64_t day = 24 * 60 * 60;
    constexpr std::int64_t now = 1'800'000'000;
    const auto name = [](std::int64_t time) { return ".mutt-cache/trash/" + std::to_string(time) + "-x"; };
    for (const std::string& folder : {name(now - 31 * day), name(now - 29 * day), std::string(".mutt-cache/trash/mine")}) {
        REQUIRE(project.files().createFolder(project.full(folder + "/deep")).ok());
        project.write(folder + "/deep/a.txt", "x");
    }
    emptyTrash(project.files(), project.engine.projectFolder(), now);
    CHECK_FALSE(project.files().isFolder(project.full(name(now - 31 * day))));
    CHECK(project.has(name(now - 29 * day) + "/deep/a.txt"));
    CHECK(project.has(".mutt-cache/trash/mine/deep/a.txt"));
}
