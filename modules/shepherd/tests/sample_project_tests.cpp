#include <cstdlib>
#include <filesystem>
#include <map>
#include <set>

#include "headless_editor.h"
#include "mutt/shepherd/asset_commands.h"
#include "mutt/shepherd/asset_data.h"
#include "mutt/shepherd/object_commands.h"
#include "mutt/shepherd/project_files.h"
#include "mutt/shepherd/project_settings.h"
#include "mutt/shepherd/tiled_import.h"
#include "mutt/shepherd/tile_tools.h"

// Rebuilds samples/platformer_editor from an empty project, with the commands that the panels of the editor use.
// See docs/specs/shepherd.md §10.

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;
using collie::Array;
using collie::Object;
using dachshund::Cell;
using dachshund::Tile;
using dachshund::Tilemap;
namespace fs = std::filesystem;

namespace {

const std::string original = MUTT_SAMPLES_FOLDER "/platformer";
const std::string committed = MUTT_SAMPLES_FOLDER "/platformer_editor";

struct TemporaryFolder {
    fs::path path = fs::temp_directory_path() / ("mutt-sample-" + Id64::random().toString());
    TemporaryFolder() { fs::create_directories(path); }
    ~TemporaryFolder() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
};

template <class T>
T ok(Result<T> result) {
    INFO((result ? "" : result.error().text()));
    REQUIRE(result.ok());
    return std::move(result).value();
}
void ok(const Result<void>& result) {
    INFO((result ? "" : result.error().text()));
    REQUIRE(result.ok());
}

class Builder {
public:
    explicit Builder(const std::string& folder) : editor_({.projectFolder = folder}), document_(editor_.document) {}

    void build() {
        settings();
        assets();
        ok(document_.open("res://scenes/main.scene"));
        scene("level1.scene", "Level", "level");
        ok(document_.save());
        ok(renameAsset(document_, "res://scenes/main.scene", "level1"));
        ok(document_.open(ok(createScene(document_, "res://scenes", "home"))));
        scene("home.scene", "Trophies", "home");
        ok(document_.save());
        CHECK(findMissing(document_).empty());
        CHECK(editor_.engine.log().errorCount() == 0);
        CHECK(editor_.engine.log().warningCount() == 0);
    }

private:
    void settings() {
        // The input map and the layers are those of the original.
        const auto& files = editor_.engine.platform().files();
        const Object project = ok(collie::parseFile(ok(files.readText(original + "/project.mutt")), "mutt.project", 1));
        for (const auto& [name, data] : *project.find("sections")->asObject()) {
            Object section = *data.asObject();
            if (name == "window") {
                section.set("title", "Mutt Platformer, made in the editor");
            }
            ok(changeSection(document_, "Change Settings", name, std::move(section)));
        }
    }

    void clip(const std::string& name, const std::string& image, bool loop,
              std::initializer_list<std::pair<int, double>> frames) {
        const std::string path = ok(createClip(document_, "res://animations", name, image, {32, 32}));
        ClipData data = ok(readClip(document_, path));
        const std::vector<ClipData::Frame> all = std::exchange(data.frames, {});
        for (const auto& [number, duration] : frames) {
            data.frames.push_back({all.at(static_cast<std::size_t>(number)).region, duration});
        }
        data.loop = loop;
        ok(changeClip(document_, path, "Arrange Frames", data));
    }

    void assets() {
        ok(createFolder(document_, "res://", "art"));
        ok(createFolder(document_, "res://", "animations"));
        for (const std::string folder : {"art", "scripts"}) {
            std::vector<std::string> files;
            for (const auto& entry : ok(editor_.engine.platform().files().list(original + "/" + folder))) {
                if (!entry.name.ends_with(".meta")) {
                    files.push_back(original + "/" + folder + "/" + entry.name);
                }
            }
            CHECK(ok(importFiles(document_, files, "res://" + folder)).skipped.empty());
        }
        const std::string tileset = ok(createTileset(document_, "res://", "tiles", "res://art/tiles.png", {32, 32}));
        ok(setCollision(document_, tileset, {0, 1, 2, 3}, {.collision = Tile::Collision::Full}));
        clip("idle", "res://art/dog.png", true, {{0, 0.6}, {1, 0.4}});
        clip("run", "res://art/dog.png", true, {{2, 0.09}, {3, 0.07}, {4, 0.07}, {5, 0.09}});
        clip("jump", "res://art/dog.png", false, {{6, 0.1}});
        clip("coin", "res://art/coin.png", true, {{0, 0.25}, {1, 0.1}, {2, 0.1}, {3, 0.1}});
    }

    // Paints what a tilemap of the original shows, one stroke for each row of equal tiles.
    void paint(const TileLayer& layer, const Tilemap& guide) {
        const dachshund::CellArea area = guide.usedArea().value();
        for (int y = area.low.y; y <= area.high.y; ++y) {
            for (int x = area.low.x; x <= area.high.x;) {
                const int tile = guide.getTile(x, y);
                int end = x;
                while (end < area.high.x && guide.getTile(end + 1, y) == tile) {
                    ++end;
                }
                if (tile != Tilemap::empty) {
                    TileStroke stroke(document_, layer, TileTool::Brush, {1, 1, {tile}}, {x, y}, area);
                    stroke.moveTo({end, y});
                    ok(stroke.commit());
                }
                x = end + 1;
            }
        }
    }

    void scene(const std::string& guideFile, const std::string& manager, const std::string& managerScript) {
        terrier::HeadlessEngine guide({.copyOf = original});
        guide.loadScene("res://scenes/" + guideFile);
        const auto place = [&](const char* name) { return guide.find(name)->transform().worldPosition(); };
        const auto script = [&](const std::string& name) {
            return editor_.asset(("res://scripts/" + name + ".lua").c_str(), "Script");
        };

        const TileLayer ground = ok(addTilemap(document_, "res://tiles.tileset", {}));
        paint(ground, *guide.find("Ground")->getComponent<Tilemap>());
        const TileLayer scenery = ok(addTileLayer(document_, ground));
        paint(scenery, *guide.find("Scenery")->getComponent<Tilemap>());
        {
            CommandScope edit(document_, "Name Layers");
            edit.object(ground.object).set("name", "Ground");
            edit.object(scenery.object)
                .set("name", "Scenery")
                .set("Tilemap.renderLayer", "background")
                .set("Tilemap.order", 0);
            ok(edit.commit());
        }

        const std::string_view managerParts[] = {"Script"};
        const Id64 managerId = ok(createObject(document_, manager, {}, place(manager.c_str()), managerParts));
        const std::string_view houseParts[] = {"SpriteRenderer", "BoxCollider", "Script"};
        const Id64 house = ok(createObject(document_, "Doghouse", {}, place("Doghouse"), houseParts));
        const std::string_view playerParts[] = {"SpriteRenderer", "Animator", "CharacterController", "Script"};
        const Id64 player = ok(createObject(document_, "Player", {}, place("Player"), playerParts));
        {
            CommandScope edit(document_, "Set Up");
            edit.object(managerId).set("Script.script", script(managerScript));
            edit.object(house)
                .set("SpriteRenderer.sprite", editor_.asset("res://art/house.png", "Texture"))
                .set("SpriteRenderer.layer", "background")
                .set("BoxCollider.layer", "pickup")
                .set("BoxCollider.size", Vec2{0.6f, 1})
                .set("BoxCollider.offset", Vec2{0, -0.5f})
                .set("BoxCollider.isTrigger", true)
                .set("Script.script", script("goal"));
            edit.object(player)
                .set("SpriteRenderer.order", 1)
                .set("Animator.clip", editor_.asset("res://animations/idle.anim", "AnimationClip"))
                .set("CharacterController.layer", "player")
                .set("CharacterController.size", Vec2{0.7f, 0.9f})
                .set("CharacterController.offset", Vec2{0, -0.05f})
                .set("Script.script", script("player"));
            edit.object(editor_.id("Camera"))
                .set("transform.position", place("Camera"))
                .set("Camera.height", 11)
                .set("Camera.background", *Color::parse("#7EC8E3FF"))
                .set("Camera.follow", editor_.reference("Player"))
                .set("Camera.followOffset", Vec2{0, 2});
            ok(edit.commit());
        }
        coins(guide);
    }

    // One coin is made by hand, and the others are copies of it.
    void coins(terrier::HeadlessEngine& guide) {
        const auto originals = guide.world().scene().findAll("Coin");
        if (originals.empty()) {
            return;
        }
        const Id64 group = ok(createObject(document_, "Coins"));
        const std::string_view parts[] = {"SpriteRenderer", "Animator", "CircleCollider", "Script"};
        Id64 last = ok(createObject(document_, "Coin", group, originals.front()->transform().worldPosition(), parts));
        {
            CommandScope edit(document_, "Set Up Coin");
            edit.object(last)
                .set("Animator.clip", editor_.asset("res://animations/coin.anim", "AnimationClip"))
                .set("CircleCollider.layer", "pickup")
                .set("CircleCollider.radius", 0.35)
                .set("CircleCollider.isTrigger", true)
                .set("Script.script", editor_.asset("res://scripts/coin.lua", "Script"));
            ok(edit.commit());
        }
        for (std::size_t i = 1; i < originals.size(); ++i) {
            const Id64 source[] = {last};
            last = ok(duplicateObjects(document_, source)).front();
            CommandScope edit(document_, "Move Coin");
            edit.object(last).set("name", "Coin").set("transform.position", originals[i]->transform().worldPosition());
            ok(edit.commit());
        }
    }

    HeadlessEditor editor_;
    Document& document_;
};

// The files of a project, without those that belong to one computer.
std::map<std::string, std::string> contentOf(const std::string& folder) {
    std::map<std::string, std::string> files;
    const auto platform = newfoundland::createNullPlatform();
    for (const auto& entry : fs::recursive_directory_iterator(folder)) {
        const std::string path = fs::relative(entry.path(), folder).generic_string();
        if (entry.is_regular_file() && !path.starts_with(".mutt-cache")) {
            files[path] = ok(platform->files().readText(entry.path().generic_string()));
        }
    }
    return files;
}

// IDs are random, so each is replaced by the number of its first use. What refers to what can still be compared.
std::map<std::string, std::string> withoutIds(std::map<std::string, std::string> files) {
    std::map<std::string, int> numbers;
    const auto isHex = [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); };
    for (auto& [path, text] : files) {
        if (path.ends_with(".png")) {
            continue;
        }
        std::string result;
        for (std::size_t i = 0; i < text.size();) {
            std::size_t end = i;
            if (text[i] == '"') {
                for (end = i + 1; end < text.size() && isHex(text[end]);) {
                    ++end;
                }
            }
            const std::size_t length = end - i;
            if ((length == 17 || length == 33) && end < text.size() && text[end] == '"') {
                const std::string id = text.substr(i + 1, length - 1);
                const auto [number, added] = numbers.try_emplace(id, static_cast<int>(numbers.size()));
                result += "\"#" + std::to_string(number->second) + "\"";
                i = end + 1;
            } else {
                result += text[i++];
            }
        }
        text = std::move(result);
    }
    return files;
}

}  // namespace

TEST_CASE("the sample made in the editor is rebuilt from an empty project by commands") {
    const TemporaryFolder temporary;
    const std::string folder = (temporary.path / "platformer_editor").generic_string();
    {
        const auto platform = newfoundland::createNullPlatform();
        ok(createProject(platform->files(), folder, "Mutt Platformer (editor)"));
        Builder(folder).build();
    }
    // After a change that is meant to change the sample, this writes the new version.
    if (const char* update = std::getenv("MUTT_UPDATE_SAMPLE"); update && std::string_view(update) == "1") {
        REQUIRE_FALSE(fs::exists(committed));  // the old one has to be deleted by hand
        fs::copy(folder, committed, fs::copy_options::recursive);
        fs::remove_all(fs::path(committed) / ".mutt-cache");
    }
    const auto built = withoutIds(contentOf(folder));
    auto committedFiles = contentOf(committed);
    committedFiles.erase("README.md");  // written by hand for people, and not a part of the project
    const auto expected = withoutIds(std::move(committedFiles));
    std::set<std::string> names;
    for (const auto& [path, text] : built) {
        names.insert(path);
    }
    for (const auto& [path, text] : expected) {
        INFO(path);
        CHECK(names.erase(path) == 1);
        const auto other = built.find(path);
        CHECK((other != built.end() && other->second == text));
    }
    CHECK(names.empty());
}

// Imports the maps again after a change to them or to the import. The target mutt_update_samples keeps the result.
TEST_CASE("the maps of Night Watch are what the import makes of their files from Tiled") {
    const std::string sample = MUTT_SAMPLES_FOLDER "/night_watch";
    const bool update = std::getenv("MUTT_UPDATE_SAMPLES") != nullptr;
    terrier::HeadlessOptions options;
    (update ? options.projectFolder : options.copyOf) = sample;
    HeadlessEditor editor(std::move(options));
    for (const std::string map : {"farm", "forest"}) {
        CAPTURE(map);
        const std::string prefab = "res://maps/" + map + ".prefab";
        const TiledPlan plan = ok(planTiledImport(editor.document, editor.engine.projectFolder() + "/maps/" + map + ".tmj", prefab));
        CHECK(plan.warning.empty());
        if (!update) {
            CHECK(plan.changed.empty());
        }
        const std::size_t steps = editor.document.history().commandCount();
        ok(importTiledMap(editor.document, plan));
        if (!update) {
            CHECK(editor.document.history().commandCount() == steps);  // nothing is different
        }
    }
    CHECK(editor.engine.log().errorCount() == 0);
    CHECK(editor.engine.log().warningCount() == 0);
}
