#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <filesystem>
#include <memory>

#include "mutt/basenji/assert.h"
#include "mutt/basenji/id.h"
#include "mutt/bernard/export.h"

using namespace mutt;
using namespace mutt::bernard;

namespace {

// Assets are only text here, because an export does not look at what they become.
template <int number>
struct Data {
    static constexpr const char* assetTypeName = number == 0 ? "Data" : "Script";
    using Decoded = std::string;
    std::string text;
};
template <int number>
struct DataLoader final : labrador::AssetLoader<Data<number>> {
    Result<std::string> decode(std::span<const std::byte>, const collie::Value&) override { return std::string(); }
    Result<std::unique_ptr<Data<number>>> finalize(std::string, labrador::LoadContext&) override {
        return std::make_unique<Data<number>>();
    }
};

struct Project {
    newfoundland::FileSystem files;
    std::string root =
        (std::filesystem::temp_directory_path() / ("mutt-export-" + Id64::random().toString())).generic_string();
    std::unique_ptr<labrador::AssetManager> assets;

    Project() {
        basenji::setMainThread();
        project("");
        write("start.scene", R"({"format": "mutt.scene"})");
    }
    ~Project() {
        assets.reset();
        std::error_code ignored;
        std::filesystem::remove_all(root, ignored);
    }
    void write(const std::string& name, const std::string& text) const {
        const std::string path = root + "/game/" + name;
        REQUIRE(files.createFolder(path.substr(0, path.rfind('/'))).ok());
        REQUIRE(files.writeAtomic(path, text).ok());
    }
    void project(const std::string& sections) const {
        write("project.mutt", R"({"format": "mutt.project", "version": 1, "name": "Good Boy",
            "startScene": "res://start.scene", "sections": {)" + sections + "}}");
    }
    Result<ExportPlan> plan() {
        assets = std::make_unique<labrador::AssetManager>(files, labrador::AssetFolders{root + "/game", root + "/user"});
        assets->addLoader<Data<0>>("data", {".scene", ".png"}, std::make_unique<DataLoader<0>>());
        assets->addLoader<Data<1>>("script", {".lua"}, std::make_unique<DataLoader<1>>());
        REQUIRE(assets->openIndex(labrador::IndexSource::Scan).ok());
        return planExport(*assets);
    }
    std::vector<std::string> chosen() {
        auto result = plan();
        INFO((result ? std::string() : result.error().text()));
        REQUIRE(result.ok());
        return result->files;
    }
    std::string failure() {
        const auto result = plan();
        REQUIRE_FALSE(result.ok());
        return result.error().text();
    }
};

using Files = std::vector<std::string>;

}  // namespace

TEST_CASE("references are followed from the first scene, and the rest is left out and listed") {
    Project project;
    project.write("start.scene", R"({"a": [{"path": "res://art/hero.png"}], "next": "res://two.scene"})");
    project.write("two.scene", R"({"b": {"path": "res://art/tree.png"}})");
    project.write("art/hero.png", "x");
    project.write("art/tree.png", "x");
    project.write("art/old.png", "x");
    project.write("notes.md", "not an asset");

    const auto plan = project.plan();

    REQUIRE(plan.ok());
    CHECK(plan->name == "Good Boy");
    CHECK(plan->files == Files{"art/hero.png", "art/tree.png", "start.scene", "two.scene"});
    CHECK(plan->leftOut == Files{"res://art/old.png"});
    CHECK(plan->index.entries().size() == 4);
    CHECK_FALSE(plan->index.find("res://art/old.png"));
}

TEST_CASE("a reference is found by its ID after a file was moved") {
    Project project;
    project.write("hero.png", "x");
    REQUIRE(project.plan().ok());
    const std::string id = project.assets->index().find("res://hero.png")->id.toString();
    project.write("start.scene", R"({"a": {"$asset": ")" + id + R"(", "path": "res://before.png"}})");
    CHECK(project.chosen() == Files{"hero.png", "start.scene"});
}

TEST_CASE("every script is included, with the assets that it names as complete strings") {
    Project project;
    project.write("unused.lua", R"(
        load("res://a.png") load('res://b.png') load([[res://c.png]])
        load("res://level" .. n .. ".png") load("res://missing.png"))");
    for (const char* name : {"a.png", "b.png", "c.png", "level1.png"}) {
        project.write(name, "x");
    }
    CHECK(project.chosen() == Files{"a.png", "b.png", "c.png", "start.scene", "unused.lua"});
}

TEST_CASE("a script can name an asset with brackets and quotes in its name") {
    Project project;
    project.write("a.lua", R"(load("res://it's [old].png") load([[res://b [1].png]]) load('res://c.png'))");
    for (const char* name : {"it's [old].png", "b [1].png", "c.png"}) {
        project.write(name, "x");
    }
    CHECK(project.chosen() == Files{"a.lua", "b [1].png", "c.png", "it's [old].png", "start.scene"});
}

TEST_CASE("files and folders can always be included") {
    Project project;
    project.write("levels/1.png", "x");
    project.write("levels/deep/data.csv", "x");
    project.write("levels2/2.png", "x");
    project.write("one.png", "x");
    project.project(R"("export": {"alwaysInclude": ["res://levels/", "res://one.png"]})");
    CHECK(project.chosen() == Files{"levels/1.png", "levels/deep/data.csv", "one.png", "start.scene"});

    project.project(R"("export": {"alwaysInclude": ["res://level/"]})");
    CHECK(project.failure().find("res://level/ should always be included") != std::string::npos);
}

TEST_CASE("all assets can be included") {
    Project project;
    project.write("unused.png", "x");
    project.project(R"("export": {"include": "all"})");
    CHECK(project.chosen() == Files{"start.scene", "unused.png"});
}

TEST_CASE("missing assets stop the export, which names what refers to them") {
    Project project;
    project.write("start.scene", R"({"a": {"path": "res://gone.png"}, "b": {"path": "res://notes.md"},
                                     "c": {"path": "engine://font.ttf"}})");
    project.write("notes.md", "x");
    const std::string message = project.failure();
    CHECK(message.find("res://start.scene refers to res://gone.png, which does not exist") != std::string::npos);
    CHECK(message.find("res://notes.md, but it is no asset") != std::string::npos);
    CHECK(message.find("engine") == std::string::npos);
}

TEST_CASE("assets that the settings of the project name are included, and its export settings are not shipped") {
    Project project;
    project.write("font.png", "x");
    project.write("icon.png", "x");
    project.project(R"("ui": {"font": {"path": "res://font.png"}}, "export": {"icon": "res://icon.png"})");
    const auto plan = project.plan();
    REQUIRE(plan.ok());
    CHECK(plan->files == Files{"font.png", "start.scene"});
    CHECK(plan->projectText.find("res://font.png") != std::string::npos);
    CHECK(plan->projectText.find("export") == std::string::npos);
}

TEST_CASE("export settings have defaults, and mistakes in them are explained") {
    const auto read = [](const std::string& text) { return readExportSettings(collie::parse(text).value()); };
    CHECK(read("{}").value() == ExportSettings{});
    const auto settings = read(R"({"version": "1.2.0-beta", "copyright": "Me", "archive": false})").value();
    CHECK(settings.version == "1.2.0-beta");
    CHECK_FALSE(settings.archive);
    CHECK(read(R"({"signature": "x"})").ok());
    CHECK_FALSE(read(R"({"version": "new"})").ok());
    CHECK_FALSE(read(R"({"icon": "user://icon.png"})").ok());
    CHECK_FALSE(read(R"({"include": "some"})").ok());
    CHECK_FALSE(read(R"({"alwaysInclude": ["levels"]})").ok());
    CHECK_FALSE(read(R"({"archive": "yes"})").ok());
}

TEST_CASE("the program is named after the game") {
#ifdef _WIN32
    CHECK(programFileName("Good Boy") == "Good Boy.exe");
    CHECK(programFileName("What? A: Dog.") == "What_ A_ Dog.exe");
    CHECK(programFileName("...") == "Game.exe");
#else
    CHECK(programFileName("Good Boy") == "good-boy");
    CHECK(programFileName("What? A: Dog.") == "what-a-dog");
    CHECK(programFileName("...") == "game");
#endif
}

TEST_CASE("a release build that is missing or older than its code is refused, with the command that builds it") {
    Project project;
    project.write("code/a.cpp", "1");
    project.write("code/readme.txt", "1");
    const GameProgram program{project.root + "/game/program", {project.root + "/game/code"}, "build it"};
    CHECK(checkProgram(project.files, program).error().text().find("build it") != std::string::npos);

    project.write("program", "1");
    const auto now = std::filesystem::file_time_type::clock::now();
    std::filesystem::last_write_time(program.path, now);
    std::filesystem::last_write_time(project.root + "/game/code/a.cpp", now - std::chrono::hours(1));
    std::filesystem::last_write_time(project.root + "/game/code/readme.txt", now + std::chrono::hours(1));
    CHECK(checkProgram(project.files, program).ok());

    std::filesystem::last_write_time(project.root + "/game/code/a.cpp", now + std::chrono::hours(1));
    const auto old = checkProgram(project.files, program);
    REQUIRE_FALSE(old.ok());
    CHECK(old.error().text().find("a.cpp") != std::string::npos);
}

TEST_CASE("a project without an identifier gets a warning") {
    Project project;
    CHECK(project.plan()->warnings.size() == 1);
    project.write("project.mutt", R"({"format": "mutt.project", "version": 1, "name": "Good Boy",
        "identifier": "org.mutt.goodboy", "startScene": "res://start.scene"})");
    CHECK(project.plan()->warnings.empty());
}
