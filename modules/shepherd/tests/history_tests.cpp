#include <catch2/catch_test_macros.hpp>

#include "mutt/shepherd/history.h"

using namespace mutt;
using namespace mutt::shepherd;

namespace {

Command command(const std::string& name, std::size_t bytes = 0) {
    corgi::ObjectState state;
    state.data.set("text", std::string(bytes, 'x'));
    return {.name = name, .objects = {{Id64{1}, std::nullopt, state}}};
}

}  // namespace

TEST_CASE("commands are undone from the last and redone from the first") {
    History history;
    history.add(command("a"));
    history.add(command("b"));
    CHECK(history.nextUndo()->name == "b");
    CHECK(history.nextRedo() == nullptr);
    history.stepBack();
    history.stepBack();
    CHECK(history.nextUndo() == nullptr);
    CHECK(history.nextRedo()->name == "a");
    history.stepForward();
    CHECK(history.nextRedo()->name == "b");
}

TEST_CASE("a new command replaces those that were undone") {
    History history;
    history.add(command("a"));
    history.add(command("b"));
    history.stepBack();
    history.add(command("c"));
    CHECK(history.commandCount() == 2);
    CHECK(history.nextUndo()->name == "c");
    CHECK(history.nextRedo() == nullptr);
}

TEST_CASE("the change mark follows the saved position") {
    History history;
    CHECK_FALSE(history.isChanged());
    history.add(command("a"));
    CHECK(history.isChanged());
    history.markSaved();
    history.add(command("b"));
    CHECK(history.isChanged());
    history.stepBack();
    CHECK_FALSE(history.isChanged());
    history.stepBack();
    CHECK(history.isChanged());

    SECTION("a saved state that was replaced never comes back") {
        history.add(command("c"));
        CHECK(history.isChanged());
        history.stepBack();
        CHECK(history.isChanged());
    }
    SECTION("clearing starts from a saved state") {
        history.clear();
        CHECK_FALSE(history.isChanged());
        CHECK(history.commandCount() == 0);
    }
}

TEST_CASE("a command that only changes files does not mark the scene as changed") {
    History history;
    const Command files{.name = "Move", .moves = {{"a", "b"}}};
    history.add(files);
    CHECK_FALSE(history.isChanged());
    history.add(command("a"));
    history.markSaved();
    history.add(files);
    CHECK_FALSE(history.isChanged());
    history.stepBack();
    CHECK_FALSE(history.isChanged());
    history.dropRedo();
    CHECK(history.nextRedo() == nullptr);
    history.stepBack();
    CHECK(history.isChanged());
    history.stepForward();
    history.dropUndo();
    CHECK(history.isChanged());
}

TEST_CASE("the history forgets its oldest commands") {
    SECTION("beyond a number of commands") {
        History history({.commands = 3});
        for (const char* name : {"a", "b", "c", "d"}) {
            history.add(command(name));
        }
        CHECK(history.commandCount() == 3);
        for (int i = 0; i < 3; ++i) {
            history.stepBack();
        }
        CHECK(history.nextRedo()->name == "b");
        CHECK(history.isChanged());  // the saved state came before a
    }
    SECTION("beyond a size, but never the newest") {
        History history({.bytes = 10'000});
        history.add(command("a", 6'000));
        history.add(command("b", 6'000));
        CHECK(history.commandCount() == 1);
        history.add(command("c", 50'000));
        CHECK(history.commandCount() == 1);
        CHECK(history.nextUndo()->name == "c");
        CHECK(history.bytes() > 50'000);
        CHECK(history.bytes() < 60'000);
    }
}
