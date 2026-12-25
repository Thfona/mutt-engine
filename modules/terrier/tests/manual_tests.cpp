#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <string>
#include <vector>

#include "mutt/corgi/game_object.h"
#include "mutt/husky/script.h"
#include "mutt/terrier/headless_engine.h"

// Runs every Lua example of docs/wiki/manual, and every complete script in the README of a module, inside the first level of samples/good_boy.

using namespace mutt;
using namespace mutt::terrier;

namespace {

struct Example {
    std::string page;
    int line = 0;
    std::string code;
    std::string file;  // under which other examples of the page use it. Empty for a script that belongs to an object
};

std::vector<Example> readExamples() {
    std::vector<std::filesystem::path> pages;
    for (const auto& entry : std::filesystem::directory_iterator(MUTT_MANUAL_FOLDER)) {
        pages.push_back(entry.path());
    }
    std::ranges::sort(pages);
    for (const char* module : {"corgi", "greyhound", "dalmatian", "boxer", "vizsla", "husky", "dachshund", "bloodhound",
                               "poodle", "papillon", "basset", "labrador"}) {
        pages.push_back(std::filesystem::path(MUTT_MODULES_FOLDER) / module / "README.md");
        REQUIRE(std::filesystem::exists(pages.back()));
    }
    std::vector<Example> examples;
    for (const auto& page : pages) {
        std::ifstream file(page);
        std::string text;
        std::string before;  // the last line that is not empty
        bool inside = false;
        for (int line = 1; std::getline(file, text); ++line) {
            if (!text.empty() && text.back() == '\r') {
                text.pop_back();
            }
            if (inside && text != "```") {
                examples.back().code += text + "\n";
            } else if (inside) {
                inside = false;
                // Many READMEs only show a few lines from a script.
                if (page.filename() == "README.md" && examples.back().code.find("\nreturn ") == std::string::npos) {
                    examples.pop_back();
                }
            } else if (text == "```lua" || text == "```hlsl" || text == "```json") {
                inside = true;
                examples.push_back({(page.parent_path().filename() / page.filename()).generic_string(), line, {}, {}});
                // Such as "This is `scripts/score.lua`:"
                std::smatch found;
                if (std::regex_search(before, found, std::regex("This is `([a-z]+/[a-z_]+\\.[a-z]+)`"))) {
                    examples.back().file = found[1];
                }
            } else if (!text.empty()) {
                before = text;
            }
        }
    }
    return examples;
}

void write(const std::string& path, const std::string& text) {
    std::ofstream(path, std::ios::binary) << text;
}

// Creates the elements that the examples with a canvas look for.
void addElements(corgi::World& world, corgi::GameObject& canvas) {
    const auto add = [&](const char* name, std::initializer_list<const char*> components) {
        corgi::GameObject* element = world.scene().createObject(name, &canvas);
        for (const char* component : components) {
            const collie::TypeInfo* type = world.registry().findByName(component);
            REQUIRE(type);
            REQUIRE(element->addComponent(*type).ok());
        }
    };
    add("Play", {"UIImage", "UIButton"});
    add("Quit", {"UIImage", "UIButton"});
    add("Bar", {"UIImage"});
    add("Label", {"UIText"});
}

// Sets up the languages that the page about them adds in the editor.
void useTexts(const std::string& folder) {
    std::ifstream before(folder + "/project.mutt");
    std::string text(std::istreambuf_iterator<char>(before), {});
    before.close();
    const std::string sections = "\"sections\": {";
    const auto place = text.find(sections);
    REQUIRE(place != std::string::npos);
    text.insert(place + sections.size(),
                R"("localization": {"languages": {"en": {"path": "res://text/en.strings"},
                                                  "de": {"path": "res://text/en.strings"}}},)");
    write(folder + "/project.mutt", text);
}

}  // namespace

TEST_CASE("every Lua example of the manual runs without a problem") {
    const std::vector<Example> examples = readExamples();
    REQUIRE(examples.size() >= 25);
    for (const Example& example : examples) {
        INFO(example.page << ":" << example.line);
        if (!example.file.empty() && !example.file.ends_with(".lua")) {
            continue;  // used by the scripts of its page
        }
        // The scripts of the sample have some of the same names.
        HeadlessOptions options;
        options.copyOf = std::string(MUTT_SAMPLES_FOLDER) + "/good_boy";
        const HeadlessEngine copy(std::move(options));
        const std::string& folder = copy.projectFolder();
        for (const Example& shared : examples) {
            if (!shared.file.empty() && shared.page == example.page) {
                const std::string path = folder + "/" + shared.file;
                std::filesystem::create_directories(std::filesystem::path(path).parent_path());
                write(path, shared.code);
            }
        }
        const std::string name = example.file.empty() ? "scripts/example.lua" : example.file;
        write(folder + "/" + name, example.code);
        // Like in a game, this also adds the components that the example requires.
        write(folder + "/scripts/host.lua",
              "local Host = {}\nfunction Host:OnCreate() self.gameObject:addScript(\"res://scripts/example.lua\") end\n"
              "return Host\n");
        if (example.page == "manual/languages.md") {
            useTexts(folder);
        }
        HeadlessEngine engine({.projectFolder = folder});
        corgi::World& world = engine.loadScene("res://scenes/level1.scene");
        engine.run(5);
        corgi::GameObject& object = *world.scene().createObject("Example");
        object.transform().setPosition(engine.find("Player")->transform().position());
        if (example.code.find("\"Canvas\"") != std::string::npos) {
            addElements(world, object);
        }
        if (example.file.empty()) {
            const auto script = engine.engine().assets().load<husky::ScriptAsset>("res://scripts/host.lua");
            REQUIRE(object.addComponent<husky::Script>()->setScript(script).ok());
        }
        engine.run(30);
        for (const char* input : {"key:D", "key:Space", "key:Enter", "key:K", "key:A"}) {
            engine.press(input);
            engine.run(20);
            engine.release(input);
            engine.run(20);
        }
        engine.run(60);
        for (const beagle::LogMessage& message : engine.log().messages()) {
            if (message.severity >= beagle::Severity::Warning) {
                FAIL_CHECK(message.text);
            }
        }
    }
}
