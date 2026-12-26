#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <optional>
#include <thread>

#include "mutt/bernard/export.h"
#include "mutt/corgi/game_object.h"
#include "mutt/dalmatian/image.h"
#include "mutt/dalmatian/material.h"
#include "mutt/dalmatian/sprite_renderer.h"
#include "mutt/newfoundland/process.h"
#include "mutt/terrier/headless_engine.h"

// Whole exports, with the real program for games. See docs/specs/bernard.md §7.

using namespace mutt;
using namespace mutt::terrier;

namespace {

constexpr const char* sceneText = R"({"format": "mutt.scene", "version": 1, "objects": [
  {"id": "0000000000000001", "name": "Dog", "components": [
    {"id": "0000000000000002", "type": "Script", "properties": {"script": {"path": "res://dog.lua"}}}]}]})";

struct Exports {
    HeadlessEngine engine;
    std::string root =
        (std::filesystem::temp_directory_path() / ("mutt-exports-" + Id64::random().toString())).generic_string();
    std::string out = root + "/the game";
    const newfoundland::FileSystem& files = engine.platform().files();

    explicit Exports(HeadlessOptions options) : engine(std::move(options)) { REQUIRE(files.createFolder(root).ok()); }
    ~Exports() {
        std::error_code ignored;
        std::filesystem::remove_all(root, ignored);
    }
    Result<bernard::ExportResult> make(bool archive = true, std::string program = MUTT_WHIPPET,
                                       std::function<bool(float, std::string_view)> progress = {}) {
        auto plan = bernard::planExport(engine.engine().assets());
        INFO((plan ? std::string() : plan.error().text()));
        REQUIRE(plan.ok());
        plan->settings.archive = archive;
        auto result = bernard::runExport(files, *plan, {out, std::move(program), std::move(progress)});
        UNSCOPED_INFO((result ? std::string() : result.error().text()));
        return result;
    }
    // What is beside the exported game. A failed export must not leave anything.
    std::size_t entries() const { return files.list(root)->size(); }
    std::string text(const std::string& name) const { return files.readText(out + "/" + name).value(); }
};

HeadlessOptions smallGame() {
    return {.files = {{"project.mutt", R"({"format": "mutt.project", "version": 1, "name": "Good Boy",
                                           "startScene": "res://a.scene"})"},
                      {"a.scene", sceneText},
                      {"dog.lua", "return {}"},
                      {"licenses/font.txt", "a license"}}};
}

HeadlessOptions platformer() {
    HeadlessOptions options;
    options.copyOf = std::string(MUTT_SAMPLES_FOLDER) + "/platformer";
    return options;
}

// Where the player is during a run with the same input.
std::vector<Vec2> play(const std::string& folder) {
    HeadlessEngine engine({.projectFolder = folder});
    engine.loadScene("res://scenes/level1.scene");
    std::vector<Vec2> places;
    for (int frame = 0; frame < 600; ++frame) {
        if (frame == 30) {
            engine.press("key:D");
        } else if (frame % 60 == 45) {
            engine.press("key:Space");
        } else if (frame % 60 == 0) {
            engine.release("key:Space");
        }
        engine.run(1);
        const corgi::GameObject* player = engine.find("Player");
        places.push_back(player ? player->transform().worldPosition() : Vec2{});
    }
    CHECK(engine.log().errorCount() == 0);
    return places;
}

}  // namespace

TEST_CASE("an exported game works without its project, and plays like it") {
    Exports exports(platformer());
    const std::vector<Vec2> expected = play(exports.engine.projectFolder());
    const bool archive = GENERATE(true, false);

    const auto result = exports.make(archive);

    REQUIRE(result.ok());
    CHECK(result->bytes > 1'000'000);
    CHECK(exports.files.isFile(exports.out + "/game.pack") == archive);
    CHECK(exports.files.isFile(exports.out + "/project.mutt") == !archive);
    CHECK_FALSE(exports.files.isFile(exports.out + "/art/coin.png.meta"));
    REQUIRE(exports.files.removeAll(exports.engine.projectFolder()).ok());
    CHECK(newfoundland::runProgram({result->program, "--check"}).value().exitCode == 0);
    CHECK(play(exports.out) == expected);
}

TEST_CASE("an export contains the program under the name of the game, and all licenses") {
    Exports exports(smallGame());
    const auto result = exports.make();
    REQUIRE(result.ok());
    CHECK(result->program == exports.out + "/" + bernard::programFileName("Good Boy"));
    CHECK(exports.text("licenses/font.txt") == "a license");
    const std::string notices = exports.text("licenses/THIRD_PARTY_NOTICES.txt");
    for (const char* library : {"SDL 3", "Box2D", "Lua 5.4", "FreeType", "HarfBuzz", "SDL_ttf", "SDL_mixer", "Mutt"}) {
        INFO(library);
        CHECK(notices.find(library) != std::string::npos);
    }
    CHECK(notices.find("Catch2") == std::string::npos);
#ifndef _WIN32
    CHECK(exports.files.isFile(exports.out + "/good-boy.png"));
#endif
}

TEST_CASE("an export replaces an earlier one, and nothing else") {
    Exports exports(smallGame());
    REQUIRE(exports.make(false).ok());
    REQUIRE(exports.make(true).ok());
    CHECK_FALSE(exports.files.isFile(exports.out + "/a.scene"));
    CHECK(exports.entries() == 1);

    REQUIRE(exports.files.writeAtomic(exports.out + "/notes.txt", std::string_view("mine")).ok());
    const auto refused = exports.make();
    REQUIRE_FALSE(refused.ok());
    CHECK(refused.error().text().find("notes.txt") != std::string::npos);
    CHECK(exports.text("notes.txt") == "mine");

    exports.out = exports.root + "/photos";
    REQUIRE(exports.files.createFolder(exports.out).ok());
    CHECK(exports.make().ok());  // empty
    exports.out = exports.root + "/more photos";
    REQUIRE(exports.files.createFolder(exports.out).ok());
    REQUIRE(exports.files.writeAtomic(exports.out + "/dog.jpg", std::string_view("woof")).ok());
    CHECK_FALSE(exports.make().ok());
    CHECK(exports.text("dog.jpg") == "woof");
}

TEST_CASE("a failed or cancelled export leaves the earlier one as it was") {
    Exports exports(smallGame());
    REQUIRE(exports.make().ok());
    const std::string before = exports.text(".mutt-export");

    CHECK_FALSE(exports.make(true, exports.root + "/none").ok());
    CHECK_FALSE(exports.make(true, MUTT_WHIPPET, [](float done, std::string_view) { return done < 0.5f; }).ok());
    CHECK_FALSE(exports.make(true, MUTT_WHIPPET, [](float done, std::string_view) { return done < 0.9f; }).ok());

    // The check of the new export fails.
    REQUIRE(exports.files.writeAtomic(exports.engine.projectFolder() + "/dog.lua", std::string_view("return {")).ok());
    exports.engine.engine().assets().refresh();
    const auto broken = exports.make();
    REQUIRE_FALSE(broken.ok());
    CHECK(broken.error().text().find("res://dog.lua:1") != std::string::npos);

    CHECK(exports.text(".mutt-export") == before);
    CHECK(exports.entries() == 1);
    CHECK(newfoundland::runProgram({exports.out + "/" + bernard::programFileName("Good Boy"), "--check"}).value().exitCode ==
          0);
}

TEST_CASE("a game is not exported into its project") {
    Exports exports(smallGame());
    exports.out = exports.engine.projectFolder() + "/build";
    CHECK_FALSE(exports.make().ok());
    exports.out = exports.engine.projectFolder();
    CHECK_FALSE(exports.make().ok());
    exports.out = "";
    CHECK_FALSE(exports.make().ok());
}

TEST_CASE("a game is not exported into its project if the paths are written differently") {
    Exports exports(smallGame());
    const std::string project = exports.engine.projectFolder();
    const std::string name = project.substr(project.rfind('/') + 1);
    const auto refused = [&](const std::string& out) {
        exports.out = out;
        const auto result = exports.make();
        INFO(out);
        REQUIRE_FALSE(result.ok());
        CHECK(result.error().text().find("folder of the project") != std::string::npos);
    };
    refused(project + "/../" + name + "/build");
    refused(project + "/.");
    refused(project + "/..");
    std::error_code failed;
    const auto relative = std::filesystem::relative(project, failed);  // none on another disk of Windows
    if (!failed && !relative.empty()) {
        refused(relative.generic_string() + "/build");
    }
#ifdef _WIN32
    std::string upper = project;
    std::ranges::transform(upper, upper.begin(), [](char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 32) : c; });
    refused(upper + "/build");
#endif
}

TEST_CASE("an icon that is too small stops the export") {
    HeadlessOptions options = smallGame();
    options.files["project.mutt"] = R"({"format": "mutt.project", "version": 1, "name": "Good Boy",
        "startScene": "res://a.scene", "sections": {"export": {"icon": "res://icon.png"}}})";
    Exports exports(std::move(options));
    REQUIRE(exports.files.copy(std::string(MUTT_SAMPLES_FOLDER) + "/platformer/art/coin.png",
                               exports.engine.projectFolder() + "/icon.png").ok());
    exports.engine.engine().assets().refresh();
    const auto result = exports.make();
    REQUIRE_FALSE(result.ok());
    CHECK(result.error().text().find("icon") != std::string::npos);
}

TEST_CASE("the command line exports a game, and says why it cannot") {
    Exports exports(smallGame());
    const std::string project = exports.engine.projectFolder();
    const auto run = [&](std::vector<std::string> arguments) {
        arguments.insert(arguments.begin(), MUTT_BERNARD);
        return newfoundland::runProgram(arguments).value();
    };
    const auto good = run({"--project", project, "--out", exports.out, "--loose", "--program", MUTT_WHIPPET});
    INFO(good.output);
    CHECK(good.exitCode == 0);
    CHECK(exports.files.isFile(exports.out + "/project.mutt"));
    CHECK(run({"--project", project}).exitCode == 1);
    REQUIRE(exports.files.remove(project + "/dog.lua").ok());
    const auto bad = run({"--project", project, "--out", exports.out, "--program", MUTT_WHIPPET});
    CHECK(bad.exitCode == 1);
    CHECK(bad.output.find("res://a.scene refers to res://dog.lua") != std::string::npos);
}

TEST_CASE("an export waits for a program that has a file of the earlier one open for a moment") {
    Exports exports(smallGame());
    REQUIRE(exports.make().ok());
    // Such as a virus scanner. Windows cannot rename the folder in the meantime.
    std::ifstream open(exports.out + "/game.pack", std::ios::binary);
    REQUIRE(open);
    std::optional<std::jthread> scanner;
    const auto result = exports.make(true, MUTT_WHIPPET, [&](float done, std::string_view) {
        if (done > 0.9f && !scanner) {
            scanner.emplace([&] {
                std::this_thread::sleep_for(std::chrono::milliseconds(300));
                open.close();
            });
        }
        return true;
    });
    CHECK(result.ok());
}

namespace {

HeadlessOptions gameWithShaders(const std::string& shade) {
    const dalmatian::Image image{{4, 4}, std::vector<std::byte>(std::size_t{4} * 4 * 4, std::byte{255})};
    const auto png = dalmatian::encodePng(image);
    REQUIRE(png.ok());
    HeadlessOptions options = smallGame();
    options.files["a.png"] = std::string(reinterpret_cast<const char*>(png->data()), png->size());
    options.files["common.hlsli"] = "float strength;\n";
    options.files["glow.hlsl"] = "#include \"mutt/sprite.hlsli\"\n#include \"common.hlsli\"\n" + shade;
    options.files["glow.material"] =
        R"({"format": "mutt.material", "version": 1, "shader": {"path": "res://glow.hlsl"}, "values": {"strength": 2}})";
    options.files["a.scene"] = R"({"format": "mutt.scene", "version": 1, "objects": [
        {"id": "0000000000000001", "name": "Dog", "components": [
          {"id": "0000000000000002", "type": "SpriteRenderer", "properties": {
            "sprite": {"path": "res://a.png"}, "material": {"path": "res://glow.material"}}}]}]})";
    return options;
}

}  // namespace

TEST_CASE("an exported game contains its shaders compiled, and not their text") {
    Exports exports(gameWithShaders("float4 shade(Sprite sprite) { return sprite.tint * strength; }\n"));
    const bool archive = GENERATE(true, false);

    const auto result = exports.make(archive);

    REQUIRE(result.ok());
    REQUIRE(exports.files.removeAll(exports.engine.projectFolder()).ok());
    if (!archive) {
        CHECK(exports.text("glow.hlsl").find("sprite.tint") == std::string::npos);
        CHECK_FALSE(exports.files.isFile(exports.out + "/common.hlsli"));
    }
    HeadlessEngine game({.projectFolder = exports.out});
    game.loadScene("res://a.scene");
    game.run(2);
    CHECK(game.log().errorCount() == 0);
    const auto* sprite = game.find("Dog")->getComponent<dalmatian::SpriteRenderer>();
    REQUIRE(sprite->material());
    REQUIRE(sprite->material()->shader());
    CHECK(sprite->material()->shader()->inputs().values.at(0).name == "strength");
}

TEST_CASE("a mistake in a shader stops the export, which names the line") {
    Exports exports(gameWithShaders("float4 shade(Sprite sprite) { return strenght; }\n"));

    const auto plan = bernard::planExport(exports.engine.engine().assets());

    REQUIRE_FALSE(plan.ok());
    INFO(plan.error().text());
    CHECK(plan.error().text().find("res://glow.hlsl:3:") != std::string::npos);
}
