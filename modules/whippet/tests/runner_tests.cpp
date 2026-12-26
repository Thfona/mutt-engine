#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <algorithm>
#include <filesystem>
#include <map>

#include "mutt/basenji/assert.h"
#include "mutt/basenji/id.h"
#include "mutt/collie/registry.h"
#include "mutt/collie/value.h"
#include "mutt/corgi/corgi_module.h"
#include "mutt/corgi/world.h"
#include "mutt/labrador/archive.h"
#include "mutt/labrador/asset_manager.h"
#include "mutt/newfoundland/file_system.h"
#include "mutt/newfoundland/platform.h"
#include "mutt/whippet/runner.h"

using namespace mutt;
using namespace mutt::whippet;

namespace {

constexpr const char* project =
    R"({"format": "mutt.project", "version": 1, "name": "Test", "startScene": "res://a.scene"})";
constexpr const char* emptyScene = R"({"format": "mutt.scene", "version": 1, "objects": []})";

struct Folder {
    newfoundland::FileSystem files;
    std::string root =
        (std::filesystem::temp_directory_path() / ("mutt-whippet-" + Id64::random().toString())).generic_string();
    std::shared_ptr<beagle::MemorySink> log = std::make_shared<beagle::MemorySink>();

    explicit Folder(const std::map<std::string, std::string>& content = {}) {
        beagle::logger().addSink(log);
        REQUIRE(files.createFolder(root + "/game").ok());
        REQUIRE(files.createFolder(root + "/program").ok());
        for (const auto& [name, text] : content) {
            REQUIRE(files.writeAtomic(root + "/game/" + name, text).ok());
        }
    }
    ~Folder() {
        beagle::logger().removeSink(log.get());
        std::error_code ignored;
        std::filesystem::remove_all(root, ignored);
    }
    int run(std::vector<std::string> arguments, std::string program = "/program") {
        Host host;
        host.programFolder = root + program;
        host.userFolder = root + "/user";
        return runGame(arguments, std::move(host));
    }
    // Release builds need the index.
    void index() { REQUIRE(run({"--project", root + "/game", "--build-index"}) == Success); }
};

}  // namespace

TEST_CASE("a game runs for a number of frames without a window") {
    Folder folder({{"project.mutt", project}, {"a.scene", emptyScene}});
    folder.index();
    CHECK(folder.run({"--project", folder.root + "/game", "--headless", "--frames", "5"}) == Success);
    CHECK(folder.log->errorCount() == 0);
    CHECK(folder.files.isFile(folder.root + "/user/logs/game.log"));
}

TEST_CASE("a game runs without a log if the file cannot be written") {
    Folder folder({{"project.mutt", project}, {"a.scene", emptyScene}});
    folder.index();
    // A file is where the folder should be.
    REQUIRE(folder.files.createFolder(folder.root + "/user").ok());
    std::error_code ignored;
    std::filesystem::remove_all(folder.root + "/user/logs", ignored);
    REQUIRE(folder.files.writeAtomic(folder.root + "/user/logs", "x").ok());

    CHECK(folder.run({"--project", folder.root + "/game", "--headless", "--frames", "5"}) == Success);

    CHECK(folder.log->contains("the game runs without a log file"));
}

TEST_CASE("another scene can be chosen") {
    Folder folder({{"project.mutt", project}, {"b.scene", emptyScene}});
    folder.index();
    const std::string game = folder.root + "/game";
    CHECK(folder.run({"--project", game, "--headless", "--frames", "1", "--scene", "res://b.scene"}) == Success);
    CHECK(folder.run({"--project", game, "--headless", "--frames", "1"}) == NoScene);
}

TEST_CASE("each reason for not starting has its exit code") {
    Folder folder({{"project.mutt", project}, {"a.scene", "{}"}});
    const std::string game = folder.root + "/game";
    CHECK(folder.run({"--headless", "--project", folder.root + "/nowhere"}) == InvalidStart);
    CHECK(folder.run({"--headless"}) == InvalidStart);
    CHECK(folder.run({"--nonsense"}) == InvalidStart);
    folder.index();
    CHECK(folder.run({"--headless", "--frames", "1", "--project", game}) == NoScene);
}

TEST_CASE("a mistake in the window settings is found in every mode") {
    Folder folder({{"project.mutt", R"({"format": "mutt.project", "version": 1, "name": "Test",
                       "startScene": "res://a.scene", "sections": {"window": {"width": "wide"}}})"},
                   {"a.scene", emptyScene}});
    // Without one of these, a window would show the error and wait.
    const std::string mode = GENERATE("--check", "--headless", "--build-index");
    CHECK(folder.run({"--project", folder.root + "/game", mode}) == InvalidStart);
    CHECK(folder.log->contains("width"));
}

TEST_CASE("unknown entries in the project file are each reported once, and the game starts") {
    Folder folder({{"project.mutt", R"({"format": "mutt.project", "version": 1, "name": "Test", "extra": 1,
                       "startScene": "res://a.scene", "sections": {"window": {"wide": 1}, "audio": {"loud": 1},
                       "input": {"mouse": 1, "actions": {"jump": {"type": "button", "bindings": [], "help": ""}},
                                 "contexts": {"boat": {"color": 1}}}}})"},
                   {"a.scene", emptyScene}});
    folder.index();
    folder.log->clear();
    CHECK(folder.run({"--project", folder.root + "/game", "--headless", "--frames", "1"}) == Success);
    for (const std::string name : {"extra", "wide", "loud", "mouse", "help", "color"}) {
        INFO(name);
        CHECK(std::ranges::count_if(folder.log->messages(), [&](const beagle::LogMessage& message) {
                  return message.severity == beagle::Severity::Warning &&
                         message.text.find('"' + name + '"') != std::string::npos;
              }) == 1);
    }
}

TEST_CASE("a check finds assets and scripts with mistakes") {
    Folder folder({{"project.mutt", project}, {"a.scene", emptyScene}, {"good.lua", "return { OnStart = function() end }"},
                   {"list.lua", "return { properties = { speed = 2 } }"}});  // only a list of values for other scripts
    folder.index();
    const std::vector<std::string> check{"--project", folder.root + "/game", "--check"};
    CHECK(folder.run(check) == Success);

    const std::string mistake = GENERATE("return {", "return { OnStart = 1 }",
                                         "return { properties = { speed = 2 }, OnStart = function() end }",
                                         "return { requires = { 'Wings' }, OnStart = function() end }");
    REQUIRE(folder.files.writeAtomic(folder.root + "/game/good.lua", mistake).ok());
    CHECK(folder.run(check) == BadAssets);
    CHECK(folder.log->contains("res://good.lua"));
}

TEST_CASE("a check finds mistakes in a script without functions that an object has") {
    Folder folder({{"project.mutt", project}, {"data.lua", "return { properties = { speed = 2 } }"},
                   {"a.scene", R"({"format": "mutt.scene", "version": 2, "objects": [{"id": "0000000000000001",
                       "name": "A", "components": [{"type": "Script", "id": "0000000000000002",
                       "properties": {"script": {"path": "res://data.lua"}}}]}]})"}});
    folder.index();
    CHECK(folder.run({"--project", folder.root + "/game", "--check"}) == BadAssets);
}

#if !MUTT_DEV
TEST_CASE("a release build needs the asset index") {
    Folder folder({{"project.mutt", project}, {"a.scene", emptyScene}});
    CHECK(folder.run({"--headless", "--frames", "1", "--project", folder.root + "/game"}) == InvalidStart);
    CHECK(folder.log->contains("--build-index"));
}
#endif

TEST_CASE("a program beside its game loads nothing else") {
    Folder folder({{"project.mutt", project}, {"a.scene", emptyScene}});
    const std::string option = GENERATE("--project", "--scene", "--headless", "--frames", "--build-index");
    CHECK(folder.run({option, "x"}, "/game") == InvalidStart);
    CHECK(folder.log->contains(option + " cannot be used in the folder of a game"));
    CHECK(parseArguments({"--gpu", "vulkan", "--log-level", "error"}, true).ok());
}

TEST_CASE("arguments are read") {
    const auto arguments = parseArguments({"--project", "folder", "--scene", "res://x.scene", "--frames", "20", "--gpu",
                                           "d3d12", "--log-level", "warning", "--headless", "--build-index"},
                                          false);
    REQUIRE(arguments.ok());
    CHECK(arguments->project == "folder");
    CHECK(arguments->scene == "res://x.scene");
    CHECK(arguments->frames == 20);
    CHECK(arguments->gpu == "d3d12");
    CHECK(arguments->logLevel == beagle::Severity::Warning);
    CHECK(arguments->headless);
    CHECK(arguments->buildIndex);
}

TEST_CASE("mistakes in arguments are refused") {
    const std::vector<std::string> arguments =
        GENERATE(std::vector<std::string>{"--project"}, std::vector<std::string>{"--frames", "0"},
                 std::vector<std::string>{"--frames", "10x"}, std::vector<std::string>{"--gpu", "metal"},
                 std::vector<std::string>{"--log-level", "loud"}, std::vector<std::string>{"folder"});
    CHECK_FALSE(parseArguments(arguments, false).ok());
}

TEST_CASE("F3 shows and hides the outlines of colliders in development builds only") {
    basenji::setMainThread();
    using newfoundland::Key;
    using newfoundland::KeyEvent;
    using newfoundland::PlatformEvent;
    collie::TypeRegistry registry;
    corgi::CorgiModule().registerTypes(registry);
    REQUIRE(registry.finish().ok());
    const auto platform = newfoundland::createNullPlatform();
    labrador::AssetManager assets{platform->files(), {}};
    corgi::World world(registry, assets);
    const std::vector<PlatformEvent> press{KeyEvent{Key::F3, true}, KeyEvent{Key::F3, true, true},
                                           KeyEvent{Key::F3, false}};
    const std::vector<PlatformEvent> other{KeyEvent{Key::F4, true}};

    switchDebugDrawing(world, other);
    CHECK_FALSE(world.debugDraw().isEnabled("physics"));
    switchDebugDrawing(world, press);
    CHECK(world.debugDraw().isEnabled("physics") == static_cast<bool>(MUTT_DEV));
    switchDebugDrawing(world, press);
    CHECK_FALSE(world.debugDraw().isEnabled("physics"));
}

TEST_CASE("the resource report is written when the game ends") {
    Folder folder({{"project.mutt", project}, {"a.scene", emptyScene}});
    folder.index();
    const std::string file = folder.root + "/resources.json";
    CHECK(folder.run({"--project", folder.root + "/game", "--headless", "--frames", "2", "--resource-report", file}) ==
          Success);
    const auto report = collie::parse(folder.files.readText(file).value());
    REQUIRE(report.ok());
    CHECK(*report->asObject()->find("format") == collie::Value("mutt.resources"));
    CHECK(report->asObject()->find("failed")->asArray()->empty());
}

#if MUTT_DEV
TEST_CASE("a capture is written, also if the game ends before it is complete") {
    Folder folder({{"project.mutt", project}, {"a.scene", emptyScene}});
    folder.index();
    const std::string game = folder.root + "/game";
    const std::string file = folder.root + "/capture.json";
    const auto frames = [&] {
        const auto trace = collie::parse(folder.files.readText(file).value()).value();
        int count = 0;
        for (const collie::Value& event : *trace.asObject()->find("traceEvents")->asArray()) {
            const collie::Value* kind = event.asObject()->find("cat");
            count += kind && *kind == collie::Value("frame") ? 1 : 0;
        }
        return count;
    };
    CHECK(folder.run({"--project", game, "--headless", "--frames", "9", "--profile", "3", file}) == Success);
    CHECK(frames() == 3);
    CHECK(folder.run({"--project", game, "--headless", "--frames", "4", "--profile", "100", file}) == Success);
    CHECK(frames() == 4);
}
#else
TEST_CASE("a release build refuses to make a capture") {
    CHECK_FALSE(parseArguments({"--profile", "3", "capture.json"}, false).ok());
}
#endif

TEST_CASE("a capture needs a number of frames and a file") {
    CHECK_FALSE(parseArguments({"--profile"}, false).ok());
    CHECK_FALSE(parseArguments({"--profile", "0", "capture.json"}, false).ok());
    CHECK_FALSE(parseArguments({"--profile", "5"}, false).ok());
    CHECK_FALSE(parseArguments({"--profile", "5", "capture.json"}, true).ok());
}

TEST_CASE("the check loads every asset, and fails if one does not load") {
    Folder folder({{"project.mutt", project}, {"a.scene", emptyScene}, {"b.lua", "return 1 +"}});
    folder.index();
    const std::string game = folder.root + "/game";
    CHECK(folder.run({"--project", game, "--check"}) == BadAssets);
    CHECK(folder.log->contains("1 of 2 asset(s) have mistakes"));

    REQUIRE(folder.files.writeAtomic(game + "/b.lua", std::string_view("return 1")).ok());
    CHECK(folder.run({"--project", game, "--check"}) == Success);
    CHECK_FALSE(folder.files.isFolder(folder.root + "/user"));
}

TEST_CASE("a game runs from the archive beside its program") {
    Folder folder({{"project.mutt", project}, {"a.scene", emptyScene}});
    folder.index();
    const std::string game = folder.root + "/game/";
    const auto index = labrador::AssetIndex::load(folder.files, folder.root + "/game").value();
    REQUIRE(labrador::writeArchive(folder.files, folder.root + "/program/game.pack",
                                   {{"project.mutt", game + "project.mutt"}, {"a.scene", game + "a.scene"}}, index)
                .ok());
    REQUIRE(folder.files.removeAll(folder.root + "/game").ok());

    CHECK(folder.run({"--check"}) == Success);
    CHECK(folder.run({"--headless", "--frames", "1"}) == InvalidStart);
    CHECK(folder.run({"--scene", "res://a.scene"}) == InvalidStart);

    // The same from elsewhere, where frames can be counted.
    CHECK(folder.run({"--project", folder.root + "/program", "--headless", "--frames", "5"}, "/nothing") == Success);
    CHECK(folder.log->count(beagle::Severity::Error) == 2);
}

TEST_CASE("a damaged archive stops the game with an error") {
    Folder folder;
    REQUIRE(folder.files.writeAtomic(folder.root + "/program/game.pack", std::string_view("MUTTPACK")).ok());
    CHECK(folder.run({"--check"}) == InvalidStart);
    CHECK(folder.log->contains("too short"));
}
