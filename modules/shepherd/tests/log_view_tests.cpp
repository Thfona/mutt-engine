#include "mutt/shepherd/log_view.h"

#include "headless_editor.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;
using beagle::Severity;

namespace {

beagle::LogMessage message(Severity severity, std::string category, std::string text) {
    return {.time = {}, .severity = severity, .category = std::move(category), .text = std::move(text)};
}

}  // namespace

TEST_CASE("the same message several times in a row is one entry with a count") {
    LogHistory log;
    for (int i = 0; i < 3; ++i) {
        log.write(message(Severity::Info, "script", "hello"));
    }
    log.write(message(Severity::Warning, "script", "hello"));
    log.write(message(Severity::Info, "script", "hello"));

    const auto entries = log.entries({});
    REQUIRE(entries.size() == 3);
    CHECK(entries[0].count == 3);
    CHECK(entries[1].count == 1);
    CHECK(entries[2].count == 1);
    CHECK(log.counts().info == 4);
    CHECK(log.counts().warnings == 1);
}

TEST_CASE("messages are filtered by severity, category, and text") {
    LogHistory log;
    log.write(message(Severity::Info, "script", "Coin collected"));
    log.write(message(Severity::Warning, "labrador", "coin.png is large"));
    log.write(message(Severity::Error, "script", "no such field"));
    const auto count = [&](const LogFilter& filter) { return log.entries(filter).size(); };

    CHECK(count({}) == 3);
    CHECK(count({.info = false}) == 2);
    CHECK(count({.info = false, .warnings = false}) == 1);
    CHECK(count({.category = "script"}) == 2);
    CHECK(count({.text = "COIN"}) == 2);
    CHECK(count({.errors = false, .category = "script", .text = "coin"}) == 1);
    CHECK(log.categories() == std::set<std::string>{"labrador", "script"});
}

TEST_CASE("the oldest messages are dropped when there are too many") {
    LogHistory log;
    const std::size_t total = LogHistory::limit + 10;
    for (std::size_t i = 0; i < total; ++i) {
        log.write(message(Severity::Info, "script", std::to_string(i)));
    }
    const auto entries = log.entries({});
    CHECK(entries.size() == LogHistory::limit);
    CHECK(entries.front().message.text == "10");
    CHECK(static_cast<std::size_t>(log.counts().info) == LogHistory::limit);
}

TEST_CASE("an object is found by its name in a message") {
    HeadlessEditor editor;
    const Id64 door = editor.create("Door \"A\"");
    const Id64 key = editor.create("Key");
    CHECK(objectNamedIn(editor.document, "\"Nothing\" is not here, but \"Key\" is") == key);
    CHECK(objectNamedIn(editor.document, "\"Door \"A\"\" has a problem") == door);
    CHECK_FALSE(objectNamedIn(editor.document, "Key without quotes"));
}

TEST_CASE("a message leads to the file and line that it names") {
    HeadlessEditor editor({.files = {{"my script.lua", "return {}"}, {"my script.lua.lua", "return {}"}}});
    const auto& index = editor.engine.engine().assets().index();
    CHECK(assetNamedIn(index, "res://my script.lua:12: attempt to index nil") == AssetPlace{"res://my script.lua", 12});
    CHECK(assetNamedIn(index, "res://missing.png, used by res://my script.lua.lua") ==
          AssetPlace{"res://my script.lua.lua", 0});
    CHECK(assetNamedIn(index, "res://my script.lua.lua cannot be read: res://my script.lua:3:7: error") ==
          AssetPlace{"res://my script.lua", 3});
    CHECK_FALSE(assetNamedIn(index, "nothing at res://missing.png"));
}
