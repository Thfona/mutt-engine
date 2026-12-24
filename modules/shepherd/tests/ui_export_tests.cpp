#include <catch2/catch_test_macros.hpp>

#include "ui_driver.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;

namespace {

struct ExportUi : UiDriver {
    ExportUi() {
        const std::string folder = makeProject();
        const auto write = [&](const char* name, std::string_view text) {
            REQUIRE(platform().files().writeAtomic(folder + "/" + name, text).ok());
        };
        write("start.scene", R"({"format": "mutt.scene", "version": 1, "objects": []})");
        write("project.mutt", R"({"format": "mutt.project", "version": 1, "name": "Good Boy",
                                  "startScene": "res://start.scene"})");
        EditorHost host;
        host.program = {MUTT_WHIPPET, {}, "the command"};
        start(folder, std::move(host));
        click("Project", "MainMenuBar");
        click("Export...");
        frames(3);
    }
    void finish() {
        frames(3);
        REQUIRE(editor().exportWindow().job());
        editor().exportWindow().job()->wait();
        const auto& result = editor().exportWindow().job()->result();
        INFO((*result ? std::string() : result->error().text()));
        CHECK(result->ok());
        frames(3);
    }
    bool isExported(const std::string& folder) {
        return platform().files().isFile(path(folder) + "/" + bernard::programFileName("Good Boy"));
    }
    collie::Object settings() { return *session().engine().project().section("export").asObject(); }
};

}  // namespace

TEST_CASE("a game is exported beside its project, and the window lists what was left out") {
    ExportUi ui;
    ui.click("Export game", "Export");
    ui.finish();
    CHECK(ui.isExported("game-export"));
    REQUIRE(ui.has("res://square.png", "Export/Left out"));
    ui.click("res://square.png", "Export/Left out");
    ui.frames(3);
    CHECK(ui.session().selectedAssets == std::vector<std::string>{"res://square.png"});
}

TEST_CASE("another folder for the game is remembered with the project") {
    ExportUi ui;
    ui.fill("##export folder", ui.path("elsewhere"), "Export");
    ui.click("Export game", "Export");
    ui.finish();
    CHECK(ui.isExported("elsewhere"));
    ui.stop();
    ui.start(ui.path("game"));
    CHECK(ui.session().state.exportFolder == ui.path("elsewhere"));
}

TEST_CASE("the window explains why a game cannot be exported") {
    ExportUi ui;
    REQUIRE(ui.platform().files().remove(ui.path("game/start.scene")).ok());
    ui.click("Export game", "Export");
    ui.frames(3);
    CHECK_FALSE(ui.editor().exportWindow().job());
    CHECK_FALSE(ui.isExported("game-export"));
}

TEST_CASE("the settings of an export are changed in the project settings, with undo") {
    ExportUi ui;
    ui.click("Settings...", "Export");
    ui.frames(3);
    ui.fill("##version", "2.0", "Project settings");
    ui.key(ImGuiKey_Enter);
    ui.frames(3);
    CHECK(*ui.settings().find("version")->asString() == "2.0");
    ui.click("All assets in one file", "Project settings");
    ui.frames(3);
    CHECK_FALSE(*ui.settings().find("archive")->asBool());
    ui.click("Add path", "Project settings");
    ui.frames(3);
    CHECK(ui.settings().find("alwaysInclude")->asArray()->size() == 1);
    ui.session().undo();
    ui.session().undo();
    ui.session().undo();
    ui.frames(3);
    CHECK(ui.settings().empty());
}
