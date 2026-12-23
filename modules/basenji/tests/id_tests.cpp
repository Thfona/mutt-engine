#include <catch2/catch_test_macros.hpp>

#include "mutt/basenji/id.h"
#include "mutt/basenji/string_id.h"

using namespace mutt;

TEST_CASE("identifiers are written as lowercase hex and read back") {
    CHECK(Id64{0x9f2c41d07ab3e815}.toString() == "9f2c41d07ab3e815");
    CHECK(Id64{0x1}.toString() == "0000000000000001");
    CHECK(Id64::parse("9f2c41d07ab3e815") == Id64{0x9f2c41d07ab3e815});

    const Id128 id{0x7d3f0a9be1c24c7f, 0x8a51d2067be94f13};
    CHECK(id.toString() == "7d3f0a9be1c24c7f8a51d2067be94f13");
    CHECK(Id128::parse(id.toString()) == id);
}

TEST_CASE("malformed identifiers are refused") {
    CHECK_FALSE(Id64::parse(""));
    CHECK_FALSE(Id64::parse("9F2C41D07AB3E815"));
    CHECK_FALSE(Id64::parse("9f2c41d07ab3e81"));
    CHECK_FALSE(Id64::parse("9f2c41d07ab3e81g"));
    CHECK_FALSE(Id128::parse("9f2c41d07ab3e815"));
}

TEST_CASE("random identifiers are set and differ") {
    CHECK(Id64::random());
    CHECK(Id64::random() != Id64::random());
    CHECK(Id128::random() != Id128::random());
}

TEST_CASE("equal names share one string id") {
    CHECK(StringId("jump") == StringId(std::string("ju") + "mp"));
    CHECK_FALSE(StringId("jump") == StringId("run"));
    CHECK(StringId("") == StringId());
    CHECK(StringId("jump").text() == "jump");
}
