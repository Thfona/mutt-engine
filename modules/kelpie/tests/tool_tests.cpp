#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <format>
#include <string>

#include "mutt/basenji/assert.h"
#include "mutt/collie/value.h"
#include "mutt/kelpie/server.h"
#include "mutt/kelpie/tools.h"
#include "mutt/kelpie/workspace.h"
#include "project_copy.h"

using namespace mutt;
using namespace mutt::kelpie;
using namespace mutt::kelpie::test;
using collie::Object;
using collie::Value;

namespace {

struct Tools {
    Workspace workspace;
    std::vector<Tool> tools = makeTools(workspace);

    explicit Tools(const std::string& folder, bool readOnly = false)
        : workspace({.folder = folder, .readOnly = readOnly, .withoutGpu = true}) {
        basenji::setMainThread();
    }

    Result<Reply> run(const std::string& name, const std::string& arguments = "{}") {
        const auto tool = std::ranges::find(tools, name, &Tool::name);
        REQUIRE(tool != tools.end());
        const Value values = collie::parse(arguments).value();
        if (const auto checked = checkArguments(*tool, *values.asObject()); !checked) {
            return checked.error();
        }
        return tool->run(Arguments(*values.asObject()));
    }
    // The data as text without line breaks, or the text.
    std::string text(const std::string& name, const std::string& arguments = "{}") {
        const auto reply = run(name, arguments);
        REQUIRE(reply.ok());
        return reply->data.isNull() ? reply->text : writeLine(reply->data).value() + reply->text;
    }
    std::string error(const std::string& name, const std::string& arguments = "{}") {
        const auto reply = run(name, arguments);
        REQUIRE_FALSE(reply.ok());
        return reply.error().text();
    }
};

bool has(const std::string& text, std::string_view part) { return text.find(part) != std::string::npos; }

constexpr const char* scene = R"({"format": "mutt.scene", "version": 1, "objects": [
    {"id": "0000000000000001", "name": "Level", "components": []},
    {"id": "0000000000000002", "name": "Player", "parent": "0000000000000001",
     "transform": {"position": [3, 4]},
     "components": [{"id": "0000000000000003", "type": "Camera", "properties": {"height": 7.5}}]},
    {"id": "0000000000000004", "name": "Twin", "parent": "0000000000000001", "components": []},
    {"id": "0000000000000005", "name": "Twin", "components": []}]})";

}  // namespace

TEST_CASE("the project is described with its settings and assets") {
    const ProjectCopy project("night_watch");
    Tools tools(project.folder);
    const std::string info = tools.text("project_info");
    CHECK(has(info, R"("name": "Night Watch")"));
    CHECK(has(info, R"("startScene": "res://scenes/menu.scene")"));
    CHECK(has(info, R"("renderLayers": ["default", "world", "glow"])"));
    CHECK(has(info, R"("bark": {)"));
    CHECK(has(info, R"("languages": {"en")"));
    CHECK(has(info, R"("problems": [])"));

    CHECK(has(tools.text("list_assets", R"({"type": "Scene"})"), "res://scenes/farm.scene"));
    CHECK_FALSE(has(tools.text("list_assets", R"({"type": "Scene"})"), ".lua"));
    CHECK(has(tools.text("list_assets", R"({"folder": "res://scripts", "name": "DOG"})"), "res://scripts/dog.lua"));
    CHECK(has(tools.error("list_assets", R"({"type": "Cat"})"), "no type of asset"));
}

TEST_CASE("every scene and prefab of the sample games can be read") {
    for (const char* sample : {"good_boy", "night_watch"}) {
        const ProjectCopy project{std::string(sample)};
        Tools tools(project.folder);
        for (const char* type : {"Scene", "Prefab"}) {
            const auto list = tools.run("list_assets", std::string(R"({"type": ")") + type + R"("})");
            REQUIRE(list.ok());
            for (const Value& entry : *list->data.asObject()->find("assets")->asArray()) {
                const std::string path = *entry.asObject()->find("path")->asString();
                INFO(path);
                const auto tree = tools.run("read_scene", R"({"path": ")" + path + R"("})");
                REQUIRE(tree.ok());
                CHECK(tree->text.empty());  // nothing was logged
                for (const Value& object : *tree->data.asObject()->find("objects")->asArray()) {
                    const std::string id = *object.asObject()->find("id")->asString();
                    const auto read = tools.run("read_object", R"({"path": ")" + path + R"(", "object": ")" + id + R"("})");
                    REQUIRE(read.ok());
                    CHECK(*read->data.asObject()->find("id") == Value(id));
                    CHECK_FALSE(read->data.asObject()->contains("problem"));
                }
            }
        }
    }
}

TEST_CASE("components and types are described") {
    const ProjectCopy project(std::map<std::string, std::string>{});
    Tools tools(project.folder);
    CHECK(has(tools.text("describe_component"), R"("name": "SpriteRenderer")"));
    const std::string body = tools.text("describe_component", R"({"name": "CharacterController"})");
    CHECK(has(body, "\"move(velocity: Vec2, dt: number) -> MoveResult\""));
    CHECK(has(body, R"("name": "CollisionBegin")"));
    CHECK(has(tools.text("describe_component", R"({"name": "Rigidbody"})"), R"("choices": [)"));
    CHECK(has(tools.error("describe_component", R"({"name": "Sprite"})"), "SpriteRenderer"));
}

TEST_CASE("objects are found by ID, path, and unique name") {
    const ProjectCopy project({{"a.scene", scene}});
    Tools tools(project.folder);
    const auto read = [&](const std::string& object) {
        return tools.run("read_object", R"({"path": "res://a.scene", "object": ")" + object + R"("})");
    };
    for (const char* name : {"0000000000000002", "Level/Player", "Player"}) {
        const auto reply = read(name);
        REQUIRE(reply.ok());
        const std::string text = writeLine(reply->data).value();
        CHECK(has(text, R"("path": "Level/Player")"));
        CHECK(has(text, R"("position": [3, 4])"));
        CHECK(has(text, R"("height": 7.5)"));
    }
    // One of the two has exactly this path.
    CHECK(has(writeLine(read("Twin")->data).value(), "0000000000000005"));
    CHECK(has(read("Nobody").error().text(), "no object"));

    project.write("a.scene", std::string(scene).replace(std::string(scene).rfind("Twin"), 4, "Level"));
    CHECK(has(read("Level").error().text(), "0000000000000005 Level"));
}

TEST_CASE("a large scene is cut, and its parts can be read") {
    std::string objects;
    for (int i = 1; i <= 400; ++i) {
        objects += std::format(R"({}{{"id": "{:016x}", "name": "Object {}", {}"components": []}})", i > 1 ? "," : "", i, i,
                               i > 200 ? R"("parent": "00000000000000c8", )" : "");
    }
    const ProjectCopy project(
        {{"a.scene", R"({"format": "mutt.scene", "version": 1, "objects": [)" + objects + "]}"}});
    Tools tools(project.folder);
    const std::string all = tools.text("read_scene", R"({"path": "res://a.scene"})");
    CHECK(has(all, R"("notShown": 100)"));
    CHECK(has(all, R"("note")"));
    const std::string flat = tools.text("read_scene", R"({"path": "res://a.scene", "depth": 1})");
    CHECK(has(flat, R"("notShown": 200)"));
    const std::string part = tools.text("read_scene", R"({"path": "res://a.scene", "object": "Object 200"})");
    CHECK(has(part, "Object 400"));
    CHECK_FALSE(has(part, "Object 199"));
}

TEST_CASE("files are read with line numbers") {
    const ProjectCopy project({{"a.lua", "one\r\ntwo\nthree"}, {"b.bin", std::string("\0\1", 2)}, {"c.txt", ""}});
    Tools tools(project.folder);
    CHECK(tools.text("read_file", R"({"path": "res://a.lua"})") == "1\tone\n2\ttwo\n3\tthree\n");
    CHECK(tools.text("read_file", R"({"path": "res://a.lua", "first_line": 2, "lines": 1})") ==
          "2\ttwo\n(the file has 3 lines. Go on with first_line 3)\n");
    CHECK(has(tools.text("read_file", R"({"path": "res://a.lua", "first_line": 9})"), "only 3 lines"));
    CHECK(has(tools.text("read_file", R"({"path": "res://c.txt"})"), "is empty"));
    CHECK(has(tools.error("read_file", R"({"path": "res://b.bin"})"), "not a text file"));
    CHECK(has(tools.error("read_file", R"({"path": "res://missing.lua"})"), "does not exist"));
}

TEST_CASE("nothing outside the project can be read") {
    const ProjectCopy project({{"a.lua", "return 1"}, {".git/config", "secret"}});
    const ProjectCopy other({{"secret.lua", "return 2"}});
    Tools tools(project.folder);
    for (const char* path : {"res://../project.mutt", "C:/secret.lua", "/etc/passwd", "user://save", "engine://font",
                             "res://.git/config", "res://.mutt-cache/assets.index", "res://a\\\\..\\\\b"}) {
        INFO(path);
        CHECK_FALSE(tools.run("read_file", R"({"path": ")" + std::string(path) + R"("})").ok());
    }

    std::error_code failed;
    std::filesystem::create_directory_symlink(other.folder, project.folder + "/link", failed);
    if (failed) {
        SKIP("this user may not create links");
    }
    CHECK(has(tools.error("read_file", R"({"path": "res://link/secret.lua"})"), "through a link"));
    CHECK(has(tools.error("read_file", R"({"path": "res://link/new/secret.lua"})"), "through a link"));
}

TEST_CASE("changes of other programs are seen") {
    const ProjectCopy project({{"a.scene", scene}});
    Tools tools(project.folder);
    CHECK(has(tools.text("project_info"), R"("name": "Test")"));
    project.write("project.mutt", R"({"format": "mutt.project", "version": 1, "name": "Renamed"})");
    CHECK(has(tools.text("project_info"), R"("name": "Renamed")"));
    project.write("b.scene", scene);
    CHECK(has(tools.text("list_assets"), "res://b.scene"));
    project.write("a.scene", std::string(scene).replace(std::string(scene).find("Player"), 6, "Winner"));
    CHECK(has(tools.text("read_scene", R"({"path": "res://a.scene"})"), "Winner"));
}

TEST_CASE("a project that cannot be opened is a reason in every answer, until it is repaired") {
    const ProjectCopy project(std::map<std::string, std::string>{});
    project.write("project.mutt", "{");
    Tools tools(project.folder);
    CHECK(has(tools.error("project_info"), "could not be opened"));
    CHECK(has(tools.error("list_assets"), "could not be opened"));
    project.write("project.mutt", R"({"format": "mutt.project", "version": 1, "name": "Repaired"})");
    CHECK(has(tools.text("project_info"), "Repaired"));

    Tools nowhere(project.folder + "/missing");
    CHECK(has(nowhere.error("project_info"), "could not be opened"));
}

TEST_CASE("what is logged by a tool is in its answer") {
    const ProjectCopy project({{"a.scene", R"({"format": "mutt.scene", "version": 1, "objects": [{"id": "0000000000000001",
        "name": "Hero", "components": [{"id": "0000000000000002", "type": "SpriteRenderer",
        "properties": {"sprite": {"path": "res://gone.png"}}}]}]})"}});
    Tools tools(project.folder);
    CHECK(has(tools.text("read_scene", R"({"path": "res://a.scene"})"), "res://gone.png"));
}

TEST_CASE("a read-only project stays as it is") {
    const ProjectCopy project("night_watch");
    REQUIRE(project.files.remove(project.folder + "/scripts/dog.lua.meta").ok());
    const auto before = project.content();
    Tools tools(project.folder, true);
    CHECK(std::ranges::none_of(tools.tools, &Tool::changes));
    CHECK(has(tools.text("list_assets", R"({"name": "dog.lua"})"), "res://scripts/dog.lua"));
    CHECK(tools.run("read_scene", R"({"path": "res://scenes/farm.scene"})").ok());
    CHECK(project.content() == before);
}

TEST_CASE("without a graphics card, a message says why there are no pictures") {
    const ProjectCopy project({{"a.scene", scene}});
    Tools tools(project.folder);
    CHECK(has(tools.error("draw_scene", R"({"path": "res://a.scene"})"), "pictures are not possible here"));
    CHECK(has(tools.text("project_info"), R"("picturesPossible": false)"));
}
