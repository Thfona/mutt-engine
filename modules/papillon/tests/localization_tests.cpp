#include <algorithm>

#include "mutt/dalmatian/text_renderer.h"
#include "ui_fixture.h"

using namespace mutt;
using namespace mutt::papillon;
using namespace mutt::papillon::test;

namespace {

constexpr const char* english = R"({"format": "mutt.strings", "version": 1, "strings": {
    "start": "Start", "bones": "{count} of {total} bones", "only": "Only here", "bracket": "{{name}, {open"}})";
constexpr const char* german = R"({"format": "mutt.strings", "version": 1, "strings": {
    "start": "Los", "bones": "{total} Knochen, davon {count}"}})";
constexpr const char* section = R"({"default": "en", "languages": {
    "en": {"path": "res://en.strings"}, "de": {"path": "res://de.strings"}, "pt-BR": {"path": "res://pt.strings"}}})";
constexpr const char* portuguese = R"({"format": "mutt.strings", "version": 1, "strings": {"start": "Jogar"}})";

UiOptions game(std::vector<std::string> preferred = {}, const char* localization = section) {
    UiOptions options;
    options.localization = localization;
    options.languages = std::move(preferred);
    options.files = {{"en.strings", english}, {"de.strings", german}, {"pt.strings", portuguese}};
    return options;
}

collie::Var values(std::vector<std::pair<std::string, collie::Var>> fields) { return collie::VarStruct{std::move(fields)}; }

std::size_t warnings(const Ui& ui, const std::string& part) {
    return static_cast<std::size_t>(std::ranges::count_if(ui.log->messages(), [&](const beagle::LogMessage& message) {
        return message.severity == beagle::Severity::Warning && message.text.find(part) != std::string::npos;
    }));
}

}  // namespace

TEST_CASE("a new language changes every visible text in the same frame") {
    Ui ui(game());
    Canvas& canvas = ui.canvas();
    GameObject& label = ui.element("Label", canvas).gameObject();
    auto& text = *label.addComponent<UIText>();
    label.addComponent<LocalizedText>()->setKey("start");
    GameObject& sign = *ui.world->scene().createObject("Sign");
    auto& worldText = *sign.addComponent<dalmatian::TextRenderer>();
    auto& counted = *sign.addComponent<LocalizedText>();
    counted.setKey("bones");
    REQUIRE(counted.setValues(values({{"count", std::int64_t{3}}, {"total", 10.5}})).ok());
    ui.frame();
    CHECK(text.text() == "Start");
    CHECK(worldText.text() == "3 of 10.5 bones");
    std::vector<std::string> heard;
    auto& listener = *sign.addComponent<Listener>();
    listener.log = &ui.events;
    ui.frame();
    ui.world->events().subscribe<LanguageChanged>(listener,
                                                  [&](const LanguageChanged& e) { heard.push_back(e.language); });

    REQUIRE(ui.text().setLanguage("de").ok());
    ui.frame();

    CHECK(text.text() == "Los");
    CHECK(worldText.text() == "10.5 Knochen, davon 3");
    REQUIRE(ui.text().setLanguage("de").ok());
    CHECK(heard == std::vector<std::string>{"de"});
    REQUIRE(counted.setValues(values({{"count", std::int64_t{4}}, {"total", std::int64_t{10}}})).ok());
    ui.frame();
    CHECK(worldText.text() == "10 Knochen, davon 4");
}

TEST_CASE("the first language is the best one for the player") {
    const auto [preferred, expected] = GENERATE(
        std::pair(std::vector<std::string>{}, "en"), std::pair(std::vector<std::string>{"de"}, "de"),
        std::pair(std::vector<std::string>{"de-AT", "en"}, "de"), std::pair(std::vector<std::string>{"fr", "pt_br"}, "pt-BR"),
        std::pair(std::vector<std::string>{"pt-PT", "de"}, "pt-BR"), std::pair(std::vector<std::string>{"ja"}, "en"));
    CAPTURE(preferred);

    Ui ui(game(preferred));

    CHECK(ui.text().language() == expected);
    CHECK(ui.text().languages() == std::vector<std::string>{"en", "de", "pt-BR"});
}

TEST_CASE("a missing text falls back, and is logged once for each language") {
    Ui ui(game({"de"}));

    CHECK(*ui.text().get("only") == "Only here");
    CHECK(*ui.text().get("only") == "Only here");
    CHECK(*ui.text().get("nowhere") == "nowhere");
    CHECK(warnings(ui, "\"only\"") == 1);
    CHECK(warnings(ui, "\"nowhere\"") == 1);
    REQUIRE(ui.text().setLanguage("pt-BR").ok());
    CHECK(*ui.text().get("only") == "Only here");
    CHECK(warnings(ui, "\"only\"") == 2);
}

TEST_CASE("a value that is not given stays visible") {
    Ui ui(game());

    CHECK(*ui.text().get("bones", values({{"count", std::string("many")}})) == "many of {total} bones");
    CHECK(*ui.text().get("bones", values({{"count", std::string("many")}})) == "many of {total} bones");
    CHECK(warnings(ui, "\"total\"") == 1);
    CHECK(*ui.text().get("bracket") == "{name}, {open");
}

TEST_CASE("values and languages that make no sense are refused") {
    Ui ui(game());

    CHECK_FALSE(ui.text().get("bones", std::int64_t{3}).ok());
    CHECK_FALSE(ui.text().get("bones", values({{"count", true}})).ok());
    CHECK_FALSE(ui.text().setLanguage("fr").ok());
    CHECK(ui.text().language() == "en");
}

TEST_CASE("a project without languages shows the keys") {
    Ui ui;

    CHECK(ui.text().language().empty());
    CHECK(ui.text().languages().empty());
    CHECK(*ui.text().get("start") == "start");
    CHECK(warnings(ui, "no languages") == 1);
}

TEST_CASE("language settings with a mistake are refused") {
    const std::string text = GENERATE(R"([])", R"({"languages": []})", R"({"languages": {"en": 3}})", R"({"default": 1})",
                                      R"({"default": "fr", "languages": {"en": {"path": "res://en.strings"}}})");
    CAPTURE(text);
    CHECK_FALSE(readLocalizationSettings(*collie::parse(text), nullptr).ok());
}

TEST_CASE("files of texts with a mistake are refused") {
    const std::string text = GENERATE(R"({"format": "mutt.strings", "version": 1})",
                                      R"({"format": "mutt.strings", "version": 1, "strings": {"a": 1}})",
                                      R"({"format": "mutt.anim", "version": 1, "strings": {}})", "{");
    CAPTURE(text);
    CHECK_FALSE(StringTableLoader().decode(std::as_bytes(std::span(text)), {}).ok());
}

TEST_CASE("an edited file changes the texts of a running game") {
    Ui ui(game());
    GameObject& sign = *ui.world->scene().createObject("Sign");
    auto& text = *sign.addComponent<dalmatian::TextRenderer>();
    sign.addComponent<LocalizedText>()->setKey("start");
    ui.frame();
    REQUIRE(text.text() == "Start");

    ui.writeFile("en.strings", R"({"format": "mutt.strings", "version": 1, "strings": {"start": "Begin"}})");
    REQUIRE(ui.assets->reload("res://en.strings").ok());
    ui.frame();

    CHECK(text.text() == "Begin");
}
