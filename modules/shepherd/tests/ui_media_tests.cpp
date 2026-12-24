#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "mutt/papillon/localization.h"
#include "mutt/shepherd/asset_commands.h"
#include "mutt/shepherd/asset_data.h"
#include "mutt/shepherd/project_settings.h"
#include "ui_driver.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;
using Catch::Approx;
using Kind = poodle::AnimationStates::Parameter::Kind;
using Test = poodle::AnimationStates::Condition::Test;

namespace {

constexpr ImGuiKeyChord ctrl = ImGuiMod_Ctrl;
constexpr const char* clip = "res://walk.anim";
constexpr const char* states = "res://walk.states";

// One second of silence.
std::string silence() {
    std::string file;
    const auto number = [&](std::uint32_t value, int bytes) {
        for (int i = 0; i < bytes; ++i) {
            file += static_cast<char>((value >> (8 * i)) & 0xFF);
        }
    };
    file += "RIFF";
    number(36 + 16000, 4);
    file += "WAVEfmt ";
    number(16, 4);
    number(1, 2);
    number(1, 2);
    number(8000, 4);
    number(16000, 4);
    number(2, 2);
    number(16, 2);
    file += "data";
    number(16000, 4);
    file.append(16000, '\0');
    return file;
}

struct MediaUi : UiDriver {
    MediaUi() {
        const std::string folder = makeProject();
        REQUIRE(platform().files().writeAtomic(folder + "/bark.wav", silence()).ok());
        start(folder);
        REQUIRE(createClip(document(), "res://", "walk", "res://square.png", {16, 16}).ok());
        frames(3);
    }
    int problems() {
        const auto& list = session().notices().list();
        return static_cast<int>(list.size());
    }
    StatesData data() { return readStates(document(), states).value(); }
    void choose(const char* combo, const char* choice, const char* window) {
        click(combo, window);
        frames(2);
        click(choice);
        frames(3);
    }
    void openSettings(const char* page) {
        click("Edit", "MainMenuBar");
        click("Project settings...");
        frames(2);
        click(page, "Pages");
        frames(2);
    }
    collie::Object section(const char* name) { return *session().engine().project().section(name).asObject(); }
};

}  // namespace

TEST_CASE("a sound is played by a double click, and played and stopped in the Inspector") {
    MediaUi ui;
    ui.doubleClick("bark.wav", "Files");
    ui.frames(2);
    CHECK(ui.editor().assetPreview().isPlaying("res://bark.wav"));
    ui.click("Stop###play", "Inspector");
    ui.frames(2);
    CHECK_FALSE(ui.editor().assetPreview().isPlaying("res://bark.wav"));
    ui.click("Play###play", "Inspector");
    ui.frames(2);
    CHECK(ui.editor().assetPreview().isPlaying("res://bark.wav"));
    CHECK(ui.problems() == 0);
    CHECK(ui.log().errorCount() == 0);
}

TEST_CASE("the selected frames of a clip get an event") {
    MediaUi ui;
    ui.doubleClick("walk.anim", "Files");
    ui.frames(3);
    CHECK_FALSE(ui.has("##event", "Animation"));
    ui.click("Frame 2", "Animation/Timeline");
    ui.frames(2);
    ui.fill("##event", "footstep", "Animation");
    ui.key(ImGuiKey_Enter);
    ui.frames(3);
    CHECK(readClip(ui.document(), clip)->frames[1].event == "footstep");
    CHECK(readClip(ui.document(), clip)->frames[0].event.empty());
    ui.key(ctrl | ImGuiKey_Z);
    CHECK(readClip(ui.document(), clip)->frames[1].event.empty());
}

TEST_CASE("animation states are created and changed with lists") {
    MediaUi ui;
    ui.click("walk.anim", "Files");
    ui.click("+", "Assets");
    ui.click("Animation states");
    ui.click("Create", "Name of the file");
    ui.frames(3);
    REQUIRE(ui.data().states.size() == 1);
    ui.doubleClick("walk.states", "Files");
    ui.frames(3);
    const char* parameterList = "Animation/Parameters";
    const char* stateList = "Animation/States";
    const char* transitionList = "Animation/Transitions";

    ui.click("Add parameter", parameterList);
    ui.frames(3);
    ui.fill("##parameter", "speed", parameterList);
    ui.key(ImGuiKey_Enter);
    ui.frames(3);
    REQUIRE(ui.data().parameters.size() == 1);
    CHECK(ui.data().parameters[0].name == "speed");

    ui.click("Add state", stateList);
    ui.frames(3);
    REQUIRE(ui.data().states.size() == 2);
    ui.choose("##speed", "speed", stateList);
    CHECK(ui.data().states[0].speedFrom == 0);

    ui.click("Add transition", transitionList);
    ui.frames(3);
    REQUIRE(ui.data().transitions.size() == 1);
    CHECK(ui.data().transitions[0].atEnd);
    ui.click("Add condition", transitionList);
    ui.frames(3);
    ui.choose("##test", ">", transitionList);
    ui.fill("##value", "0.5", transitionList);
    // Clicking somewhere else finishes the change as well.
    ui.click("At the end", transitionList);
    ui.frames(3);
    ui.choose("##from", "Any state", transitionList);
    const auto transition = ui.data().transitions[0];
    CHECK_FALSE(transition.from);
    CHECK(transition.to == 1);
    CHECK_FALSE(transition.atEnd);
    REQUIRE(transition.when.size() == 1);
    CHECK(transition.when[0].test == Test::Greater);
    CHECK(transition.when[0].value == 0.5);
    CHECK(ui.problems() == 0);

    // A parameter in use stays, and the reason is shown.
    ui.click("x", parameterList);
    ui.frames(3);
    CHECK(ui.data().parameters.size() == 1);
    CHECK(ui.problems() == 1);
    ui.key(ctrl | ImGuiKey_Z);
    CHECK(ui.data().transitions[0].from == 0);
}

TEST_CASE("an input context gets its own actions, and those of the UI get other inputs") {
    MediaUi ui;
    ui.openSettings("Input");
    ui.click("Add context", "Page");
    ui.frames(3);
    ui.fill("Name##context", "vehicle", "Page");
    ui.key(ImGuiKey_Enter);
    ui.frames(3);
    ui.choose("Contexts below", "Keeps every input", "Page");
    ui.click("Add action", "Page");
    ui.frames(3);
    const collie::Object input = ui.section("input");
    CHECK(contextNames(input) == std::vector<std::string>{"default", "ui", "vehicle"});
    CHECK(actionsOf(input, "vehicle").contains("action"));
    CHECK(actionsOf(input, "default").empty());
    CHECK(vizsla::readInputSettings(input)->contexts[2].blocks == vizsla::Blocks::All);

    ui.choose("Context", "ui", "Page");
    ui.click("##open", "Page");
    ui.frames(2);
    ui.click("Press a key", "Page");
    ui.platform().push(newfoundland::KeyEvent{newfoundland::Key::W, true});
    ui.frames(3);
    const auto settings = vizsla::readInputSettings(ui.section("input"));
    REQUIRE(settings.ok());
    CHECK(vizsla::sourceName(settings->contexts[1].actions[0].bindings[0].positive) == "key:W");
    ui.choose("Context", "vehicle", "Page");
    ui.click("Remove context", "Page");
    ui.frames(3);
    CHECK(contextNames(ui.section("input")).size() == 2);
    CHECK(ui.problems() == 0);
}

TEST_CASE("audio groups are added and changed in the project settings") {
    MediaUi ui;
    ui.openSettings("Audio");
    ui.click("Add group", "Page");
    ui.frames(3);
    CHECK(basset::readAudioSettings(ui.section("audio"))->groups.contains("group"));
    ui.click("In a pause", "Page");  // of the first group, which is "effects"
    ui.frames(3);
    CHECK(basset::readAudioSettings(ui.section("audio"))->groups.at("effects").playsWhilePaused);
    CHECK(ui.problems() == 0);
}

TEST_CASE("the identifier of the project is checked before it is saved") {
    MediaUi ui;
    ui.openSettings("Project");
    ui.fill("##identifier", "com.example.dog", "Page");
    ui.key(ImGuiKey_Enter);
    ui.frames(3);
    CHECK(ui.session().engine().project().identifier == "com.example.dog");
    ui.fill("##identifier", "not allowed", "Page");
    ui.key(ImGuiKey_Enter);
    ui.frames(3);
    CHECK(ui.session().engine().project().identifier == "com.example.dog");
    CHECK(ui.problems() == 1);
}

#if MUTT_DEV
TEST_CASE("a capture of the game is made, looked at, and saved in the Stats panel") {
    MediaUi ui;
    ui.clickTab("Stats");
    ui.clickPage("Capture", "Stats");
    ui.frames(2);
    CHECK_FALSE(ui.has("Frames", "Stats"));
    ui.click("Capture###capture", "Stats");
    ui.frames(2);
    // It waits for the game.
    CHECK(ui.session().profiler.isCapturing());
    ui.click("Stop###capture", "Stats");
    ui.frames(2);
    ui.fill("frames", "5", "Stats");
    ui.key(ImGuiKey_Enter);
    ui.frames(2);
    ui.click("Capture###capture", "Stats");
    ui.key(ImGuiKey_F5);
    ui.frames(10);
    CHECK_FALSE(ui.session().profiler.isCapturing());
    CHECK(ui.session().profiler.capture().frames.size() == 5);
    ui.clickTab("Stats");
    ui.frames(2);
    ui.click("Frames", "Stats");
    ui.click("Systems", "Stats/All frames");
    ui.click("Save", "Stats");
    ui.frames(2);
    const std::string file = ui.session().engine().project().folder + "/.mutt-cache/captures/capture-1.json";
    CHECK(collie::parse(ui.platform().files().readText(file).value()).ok());

    // The capture stays when the game ends.
    ui.session().stop();
    ui.frames(2);
    CHECK(ui.has("Frames", "Stats"));
}
#endif

TEST_CASE("the Stats panel lists what is loaded, and selects an asset that is clicked") {
    MediaUi ui;
    const auto image = ui.session().engine().assets().load<dalmatian::Texture>("res://square.png");
    ui.clickTab("Stats");
    ui.clickPage("Resources", "Stats");
    ui.frames(2);
    ui.click("res://square.png");
    ui.frames(2);
    CHECK(ui.session().selectedAssets == std::vector<std::string>{"res://square.png"});
}

TEST_CASE("a shader and a material are created, set in the Inspector, and used by a sprite") {
    MediaUi ui;
    ui.click("+", "Assets");
    ui.click("Shader for sprites");
    ui.click("Create", "Name of the file");
    ui.frames(3);
    ui.click("shader.hlsl", "Files");
    ui.click("+", "Assets");
    ui.click("Material");
    ui.click("Create", "Name of the file");
    ui.frames(3);
    const char* path = "res://shader.material";
    REQUIRE(ui.session().selectedAssets == std::vector<std::string>{path});

    ui.choose("##choice", "add", "Inspector");
    const auto value = [&](const char* name) {
        const auto form = readMaterial(ui.document(), path);
        REQUIRE(form.ok());
        const collie::Value* found = form->data.find(name);
        return found ? collie::write(*found).value() : std::string();
    };
    CHECK(value("blend").find("add") != std::string::npos);
    ui.click("##present", "Inspector");
    ui.frames(3);
    CHECK(value("values.color").find("#FFFFFFFF") != std::string::npos);
    ui.key(ctrl | ImGuiKey_Z);
    ui.frames(2);
    CHECK(value("values.color").empty());
    CHECK(value("blend").find("add") != std::string::npos);
    CHECK(ui.problems() == 0);
    CHECK(ui.log().errorCount() == 0);
}

TEST_CASE("a game gets two languages, and its texts are written in a table") {
    MediaUi ui;
    const auto strings = [&](const char* file) {
        return ui.session().engine().assets().load<papillon::StringTable>(file, "a test")->strings();
    };
    for (const char* name : {"en", "de"}) {
        ui.click("+", "Assets");
        ui.click("String table");
        ui.fill("##name", name, "Name of the file");
        ui.click("Create", "Name of the file");
        ui.frames(3);
    }
    ui.openSettings("Languages");
    for (const std::string name : {"en", "de"}) {
        ui.fill("##new language", name, "Page");
        ui.choose("##new file", ("res://" + name + ".strings").c_str(), "Page");
        ui.click("Add language", "Page");
        ui.frames(3);
    }
    CHECK(defaultLanguage(ui.section("localization")) == "en");
    REQUIRE(languagesOf(ui.section("localization")).size() == 2);
    const ImRect settings = ImGui::FindWindowByName("Project settings")->TitleBarRect();
    ui.clickAt({settings.Max.x - settings.GetHeight() * 0.5f, settings.GetCenter().y});

    ui.doubleClick("de.strings", "Files");
    ui.frames(3);
    ui.fill("##new key", "menu.start", "Strings");
    ui.key(ImGuiKey_Enter);
    ui.frames(3);
    CHECK(strings("res://en.strings").contains("menu.start"));
    ui.fill("##en menu.start", "Start", "Strings");
    ui.key(ImGuiKey_Enter);
    ui.frames(3);
    ui.fill("##de menu.start", "Los", "Strings");
    ui.key(ctrl | ImGuiKey_Enter);
    ui.type("geht's");
    CHECK_FALSE(strings("res://de.strings").contains("menu.start"));  // not while it is being written
    ui.key(ImGuiKey_Enter);
    ui.frames(3);
    CHECK(strings("res://en.strings").at("menu.start") == "Start");
    CHECK(strings("res://de.strings").at("menu.start") == "Los\ngeht's");

    // Only what still needs a text is left.
    ui.fill("##new key", "menu.quit", "Strings");
    ui.click("Add key", "Strings");
    ui.frames(3);
    ui.click("Only missing", "Strings");
    ui.frames(2);
    CHECK(ui.has("##de menu.quit", "Strings"));
    CHECK_FALSE(ui.has("##de menu.start", "Strings"));
    ui.click("Only missing", "Strings");
    ui.frames(2);
    ui.click("x##menu.quit", "Strings");
    ui.frames(3);
    CHECK_FALSE(strings("res://en.strings").contains("menu.quit"));
    ui.key(ctrl | ImGuiKey_Z);
    CHECK(strings("res://en.strings").contains("menu.quit"));
    CHECK(ui.problems() == 0);
}
