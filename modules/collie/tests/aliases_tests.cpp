#include "mutt/collie/aliases.h"

#include <catch2/catch_test_macros.hpp>
#include <vector>

using namespace mutt;
using namespace mutt::collie;

namespace {

Object section(const char* text) { return *parse(text).value().asObject(); }

}  // namespace

TEST_CASE("aliases are taken out of a section and lead to current names") {
    Object data = section(R"({"layers": ["enemy"], "aliases": {"foe": "enemy"}})");
    const auto aliases = takeAliases(data);
    REQUIRE(aliases.ok());
    CHECK_FALSE(data.contains("aliases"));
    CHECK(currentName(*aliases, "foe") == "enemy");
    CHECK(currentName(*aliases, "other") == "other");
    Object without = section(R"({"layers": []})");
    CHECK(takeAliases(without).value().empty());
}

TEST_CASE("an alias must lead to an existing name and cannot be one") {
    const std::vector<std::string> names{"enemy", "player"};
    CHECK(checkAliases({{"foe", "enemy"}}, names).ok());
    CHECK_FALSE(checkAliases({{"foe", "friend"}}, names).ok());
    CHECK_FALSE(checkAliases({{"player", "enemy"}}, names).ok());
    Object wrong = section(R"({"aliases": {"foe": 1}})");
    CHECK_FALSE(takeAliases(wrong).ok());
    Object list = section(R"({"aliases": []})");
    CHECK_FALSE(takeAliases(list).ok());
}
