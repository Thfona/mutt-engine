#include <catch2/catch_test_macros.hpp>
#include <string>

#include "mutt/kelpie/documentation.h"

using namespace mutt;
using namespace mutt::kelpie;

namespace {
constexpr DocumentationPage pages[] = {
    {"dogs", "# Dogs\n\nAnimals that bark.\n\n## Bark\n\nMakes noise.\n\n```lua\n# no heading\n```\n\n### Volume\n\nHow loud a "
             "bark is.\n\n## Tail\n\nWags.\n"},
    {"cats", "# Cats\n\nThey do not bark, but they climb.\n"},
};
}  // namespace

TEST_CASE("a search finds the parts with all words, and those named after a word first") {
    const Documentation docs(pages);
    const auto found = docs.search("BARK");
    REQUIRE(found.size() == 4);
    CHECK(found.front()->heading == "Bark");
    REQUIRE(docs.search("bark climb").size() == 1);
    CHECK(docs.search("bark climb").front()->page == "cats");
    CHECK(docs.search("bark fly").empty());
    CHECK(docs.search("").empty());
}

TEST_CASE("a page can be read as a whole and in parts") {
    const Documentation docs(pages);
    CHECK(docs.read("cats", "").value() == pages[1].text);
    const std::string bark = docs.read("dogs", "bark").value();
    CHECK(bark.starts_with("## Bark"));
    CHECK(bark.find("# no heading") != std::string::npos);
    CHECK(bark.find("### Volume") != std::string::npos);
    CHECK(bark.find("Tail") == std::string::npos);
    CHECK(docs.read("", "").value().find("- cats: Cats") != std::string::npos);
    CHECK(docs.read("birds", "").error().text().find("- dogs: Dogs") != std::string::npos);
    CHECK(docs.read("dogs", "Wings").error().text().find("- Tail") != std::string::npos);
}

TEST_CASE("the program contains the manual and the Lua reference") {
    const Documentation& docs = documentation();
    CHECK(docs.read("scripting", "").value().starts_with("# Scripting"));
    const std::string reference = docs.read("lua", "").value();
    CHECK(reference.starts_with("# Lua reference"));
    CHECK(reference.find("too long") != std::string::npos);
    CHECK(reference.find("- CharacterController") != std::string::npos);
    CHECK(docs.read("lua", "CharacterController").value().find("| `maxGroundAngle`") != std::string::npos);
    CHECK(docs.search("subscribe event").size() > 1);
}
