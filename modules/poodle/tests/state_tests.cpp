#include "animation_fixture.h"

using namespace mutt;
using namespace mutt::poodle;
using namespace mutt::poodle::test;
using Catch::Matchers::ContainsSubstring;

namespace {

constexpr const char* character = R"({
  "format": "mutt.states", "version": 1,
  "parameters": { "speed": 0, "grounded": true, "attack": "trigger" },
  "start": "idle",
  "states": {
    "idle": { "clip": { "path": "res://idle.anim" } },
    "run": { "clip": { "path": "res://run.anim" }, "speedFrom": "speed" },
    "jump": { "clip": { "path": "res://jump.anim" } },
    "attack": { "clip": { "path": "res://attack.anim" } }
  },
  "transitions": [
    { "from": "*", "to": "attack", "when": [["attack"]] },
    { "from": "attack", "to": "idle", "atEnd": true },
    { "from": "*", "to": "jump", "when": [["grounded", "==", false]] },
    { "from": "jump", "to": "idle", "when": [["grounded", "==", true]] },
    { "from": "idle", "to": "run", "when": [["speed", ">", 0.1]] },
    { "from": "run", "to": "idle", "when": [["speed", "<=", 0.1]] }
  ]
})";

struct Character : Animation {
    Animator* animator = nullptr;
    explicit Character(const std::string& states = character) {
        clip("idle.anim", {"0.25", "0.25"}, true);
        clip("run.anim", {"0.25", "0.25", "0.25", "0.25"}, true, {"step"});
        clip("jump.anim", {"0.25"}, false);
        clip("attack.anim", {"0.25", "0.25"}, false);
        write("hero.states", states);
        animator = world->scene().createObject("Hero")->addComponent<Animator>();
        animator->setStates(assets->load<AnimationStates>("res://hero.states"));
    }
};

}  // namespace

TEST_CASE("a character moves between idle, run, and jump from parameters") {
    Character hero;
    Animator& animator = *hero.animator;
    hero.begin();
    CHECK(animator.state() == "idle");
    CHECK(animator.clip().path() == "res://idle.anim");
    CHECK(animator.isPlaying());

    REQUIRE(animator.set("speed", 1.0).ok());
    hero.frame(0.125f);
    CHECK(animator.state() == "run");
    CHECK(shown(animator) == 0);
    hero.frame(0.25f);
    CHECK(shown(animator) == 1);

    REQUIRE(animator.set("grounded", false).ok());
    hero.frame(0.125f);
    CHECK(animator.state() == "jump");
    hero.frame(5);
    CHECK(animator.state() == "jump");

    // Lands and runs on in the same frame.
    REQUIRE(animator.set("grounded", true).ok());
    hero.frame(0.125f);
    CHECK(animator.state() == "run");
}

TEST_CASE("a trigger is used only once, and atEnd waits for the clip") {
    Character hero;
    Animator& animator = *hero.animator;
    hero.begin();
    REQUIRE(animator.trigger("attack").ok());
    hero.frame(0.125f);
    CHECK(animator.state() == "attack");
    hero.frame(0.25f);
    CHECK(animator.state() == "attack");
    CHECK(shown(animator) == 1);
    hero.frame(0.25f);
    CHECK(animator.state() == "idle");
    hero.frame(0.25f);
    CHECK(animator.state() == "idle");
}

TEST_CASE("a trigger that no transition can use is forgotten") {
    Character hero(R"({"format": "mutt.states", "version": 1, "start": "a",
        "parameters": {"go": "trigger", "open": false},
        "states": {"a": {"clip": {"path": "res://idle.anim"}}, "b": {"clip": {"path": "res://run.anim"}}},
        "transitions": [{"from": "a", "to": "b", "when": [["go"], ["open", "==", true]]}]})");
    hero.begin();
    REQUIRE(hero.animator->trigger("go").ok());
    hero.frame(0);
    REQUIRE(hero.animator->set("open", true).ok());
    hero.frame(0);
    CHECK(hero.animator->state() == "a");
    REQUIRE(hero.animator->trigger("go").ok());
    hero.frame(0);
    CHECK(hero.animator->state() == "b");
}

TEST_CASE("a parameter changes the speed of a state") {
    Character hero;
    Animator& animator = *hero.animator;
    REQUIRE(animator.set("speed", 2.0).ok());  // works before the first frame
    hero.begin();
    REQUIRE(animator.state() == "run");
    hero.frame(0.25f);
    CHECK(shown(animator) == 2);
}

TEST_CASE("states that lead to each other stop after eight changes in a frame") {
    Character hero(R"({"format": "mutt.states", "version": 1, "start": "a", "parameters": {"x": 1},
        "states": {"a": {"clip": {"path": "res://run.anim"}}, "b": {"clip": {"path": "res://idle.anim"}}},
        "transitions": [{"from": "a", "to": "b", "when": [["x", "==", 1]]},
                        {"from": "b", "to": "a", "when": [["x", "!=", 0]]}]})");
    hero.begin();
    CHECK(hero.animator->state() == "a");
}

TEST_CASE("entering a state sends the event of its first frame") {
    Character hero;
    const Heard heard(*hero.animator);
    hero.begin();
    REQUIRE(hero.animator->set("speed", 1.0).ok());
    hero.frame(0.125f);
    CHECK(heard.names == std::vector<std::string>{"step"});
}

TEST_CASE("wrong use of states is an error that says why") {
    Character hero;
    Animator& animator = *hero.animator;
    hero.begin();
    const auto textOf = [](const Result<void>& result) { return result ? std::string() : result.error().text(); };
    CHECK_THAT(textOf(animator.play(animator.clip())), ContainsSubstring("choose its clip"));
    CHECK_THAT(textOf(animator.setClip({})), ContainsSubstring("choose its clip"));
    CHECK_THAT(textOf(animator.set("height", 1.0)), ContainsSubstring("no parameter called \"height\""));
    CHECK_THAT(textOf(animator.set("speed", true)), ContainsSubstring("must be a number"));
    CHECK_THAT(textOf(animator.set("grounded", 1.0)), ContainsSubstring("must be true or false"));
    CHECK_THAT(textOf(animator.set("attack", true)), ContainsSubstring("is a trigger"));
    CHECK_THAT(textOf(animator.trigger("speed")), ContainsSubstring("is not a trigger"));
    Animator& plain = hero.Animation::animator(animator.clip());
    CHECK_THAT(textOf(plain.trigger("attack")), ContainsSubstring("has no states"));
}

TEST_CASE("the state and the parameters stay when the file changes") {
    Character hero;
    Animator& animator = *hero.animator;
    hero.begin();
    REQUIRE(animator.set("speed", 1.0).ok());
    hero.frame(0.125f);
    REQUIRE(animator.state() == "run");
    std::string changed = character;
    changed.replace(changed.find("\"speed\": 0,"), 11, "\"new\": 5, \"speed\": 0,");
    changed.replace(changed.find("res://run.anim"), 14, "res://jump.anim");
    hero.write("hero.states", changed);
    REQUIRE(hero.assets->reload("res://hero.states").ok());
    hero.frame(0.125f);
    CHECK(animator.state() == "run");
    CHECK(animator.clip().path() == "res://jump.anim");
}

TEST_CASE("a broken file of states is refused with the reason") {
    const auto [text, message] = GENERATE(table<std::string, std::string>({
        {R"("start": "a")", "at least one state"},
        {R"("start": "b", "states": {"a": {"clip": {"path": "res://idle.anim"}}})", "start: there is no state called \"b\""},
        {R"("start": "a", "states": {"a": {}})", "state \"a\""},
        {R"("start": "a", "states": {"a": {"clip": {"path": "res://idle.anim"}, "speedFrom": "x"}})", "speedFrom"},
        {R"("start": "a", "parameters": {"x": "often"}, "states": {"a": {"clip": {"path": "res://idle.anim"}}})", "\"x\" must be"},
        {R"("start": "a", "states": {"a": {"clip": {"path": "res://idle.anim"}}}, "transitions": [{"from": "a", "to": "a"}])", "transition 1"},
        {R"("start": "a", "states": {"a": {"clip": {"path": "res://idle.anim"}}}, "transitions": [{"from": "a", "to": "c", "atEnd": true}])", "to: there is no state"},
        {R"("start": "a", "parameters": {"x": true}, "states": {"a": {"clip": {"path": "res://idle.anim"}}}, "transitions": [{"from": "a", "to": "a", "when": [["x", "<", false]]}])", "cannot be compared"},
        {R"("start": "a", "parameters": {"x": "trigger"}, "states": {"a": {"clip": {"path": "res://idle.anim"}}}, "transitions": [{"from": "a", "to": "a", "when": [["x", "==", true]]}])", "is a trigger"},
    }));
    CAPTURE(text);
    Character hero(R"({"format": "mutt.states", "version": 1, )" + text + "}");
    hero.begin();
    CHECK(hero.log->contains(message));
    CHECK(hero.animator->state().empty());
    CHECK(hero.animator->set("speed", 1.0).ok());  // the mistake in the file is reported only once
}
