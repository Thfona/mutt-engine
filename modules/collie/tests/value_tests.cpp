#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <limits>

#include "mutt/collie/value.h"

using namespace mutt;
using namespace mutt::collie;

namespace {
std::string roundTrip(std::string_view text) {
    return write(parse(text).value()).value();
}
}  // namespace

TEST_CASE("writing keeps the order of keys and formats lists of plain values on one line") {
    const std::string text =
        "{\n"
        "  \"zebra\": [2, 1.5],\n"
        "  \"apple\": {\n"
        "    \"list\": [\n"
        "      {\n"
        "        \"a\": null\n"
        "      }\n"
        "    ],\n"
        "    \"empty\": {},\n"
        "    \"none\": []\n"
        "  },\n"
        "  \"text\": \"quote \\\" and \xC3\xA9\"\n"
        "}\n";
    CHECK(roundTrip(text) == text);
}

TEST_CASE("numbers are written with the shortest text that reads back exactly") {
    CHECK(write(Value(0.1f)).value() == "0.1\n");
    CHECK(write(Value(0.1)).value() == "0.1\n");
    CHECK(write(Value(2.0f)).value() == "2\n");
    CHECK(write(Value(std::int64_t{9007199254740993})).value() == "9007199254740993\n");
    for (const float value : {1.0f / 3.0f, 1e-20f, 16777216.0f, 3.4e38f, -0.7f}) {
        CHECK(static_cast<float>(parse(write(Value(value)).value()).value().number()) == value);
    }
}

TEST_CASE("infinite and undefined numbers cannot be saved") {
    CHECK_FALSE(write(Value(std::numeric_limits<double>::infinity())).ok());
    CHECK_FALSE(write(Value(Array{std::nanf("")})).ok());
}

TEST_CASE("text that is not valid JSON is refused with its position") {
    const auto result = parse("{\n  \"a\": 1,\n  oops\n}");
    REQUIRE_FALSE(result.ok());
    CHECK(result.error().message().find("line 3") != std::string::npos);
    CHECK_FALSE(parse("").ok());
    CHECK_FALSE(parse("{\"a\": 1").ok());
    CHECK_FALSE(parse("\"\xFF\"").ok());
    CHECK_FALSE(parse("{\"a\": 1, \"a\": 2}").ok());
    CHECK_FALSE(parse(std::string(100'000, '[')).ok());
}

TEST_CASE("a file is checked for its format and version") {
    CHECK(parseFile(R"({"format": "mutt.scene", "version": 1})", "mutt.scene", 1).ok());

    const auto newer = parseFile(R"({"format": "mutt.scene", "version": 7})", "mutt.scene", 1);
    REQUIRE_FALSE(newer.ok());
    CHECK(newer.error().code() == ErrorCode::UnsupportedVersion);
    CHECK(newer.error().message() == "the file has version 7, but this engine supports up to version 1");

    CHECK_FALSE(parseFile(R"({"format": "mutt.scene", "version": 0})", "mutt.scene", 1).ok());
    CHECK_FALSE(parseFile(R"({"format": "mutt.anim", "version": 1})", "mutt.scene", 1).ok());
    CHECK_FALSE(parseFile(R"({"version": 1})", "mutt.scene", 1).ok());
    CHECK_FALSE(parseFile(R"({"format": "mutt.scene"})", "mutt.scene", 1).ok());
    CHECK_FALSE(parseFile("[]", "mutt.scene", 1).ok());
}

TEST_CASE("an object replaces existing keys in place") {
    Object object;
    object.set("a", 1);
    object.set("b", 2);
    object.set("a", 3);
    CHECK(object.size() == 2);
    CHECK(object.begin()->first == "a");
    CHECK(*object.find("a")->asInt() == 3);
    CHECK(object.erase("a"));
    CHECK_FALSE(object.contains("a"));
}

TEST_CASE("an object with many keys behaves like a small one") {
    Object object;
    for (int i = 0; i < 1000; ++i) {
        object.set("key" + std::to_string(i), i);
    }
    object.set("key500", "changed");
    CHECK(object.size() == 1000);
    CHECK(*object.find("key500") == Value("changed"));
    CHECK_FALSE(object.contains("key1000"));

    Object copy = object;
    CHECK(copy == object);
    copy.set("new", true);
    CHECK_FALSE(object.contains("new"));

    CHECK(object.erase("key0"));
    object.set("last", 1);
    CHECK_FALSE(object.contains("key0"));
    CHECK(*object.find("key999") == Value(999));
    CHECK(object.begin()->first == "key1");
    CHECK((object.end() - 1)->first == "last");

    // The keys can also be changed from outside.
    object.begin()->first = "renamed";
    CHECK(object.contains("renamed"));
    object.set("key1", 5);
    CHECK(object.size() == 1001);
}
