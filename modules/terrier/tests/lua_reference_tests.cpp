#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cctype>
#include <cstdlib>
#include <filesystem>

#include "mutt/husky/reference.h"
#include "mutt/terrier/headless_engine.h"
#include "mutt/terrier/lua_reference.h"

using namespace mutt;
using namespace mutt::terrier;

namespace {

constexpr const char* sourceFolder = MUTT_SOURCE_FOLDER;

// The C++ and Lua code of every module's tests.
std::string readTests(const newfoundland::FileSystem& files) {
    std::string text;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(std::string(sourceFolder) + "/modules")) {
        const std::string path = entry.path().generic_string();
        if (path.find("/tests/") != std::string::npos && path.ends_with(".cpp") &&
            !path.ends_with("lua_reference_tests.cpp")) {
            text += files.readText(path).value();
        }
    }
    // Some scripts are ordinary C++ strings, with written line breaks.
    for (std::size_t i = text.find("\\n"); i != std::string::npos; i = text.find("\\n", i)) {
        text.replace(i, 2, " ");
    }
    return text;
}

// Whether a test calls it as Lua does. C++ never has a single colon before a function.
bool isCalled(const std::string& tests, const std::string& before, const std::string& name) {
    const std::string call = before + name + "(";
    for (std::size_t i = tests.find(call); i != std::string::npos; i = tests.find(call, i + 1)) {
        const char previous = i == 0 ? ' ' : tests[i - 1];
        const bool word = std::isalnum(static_cast<unsigned char>(previous)) || previous == '_';
        if (before == ":" ? word || previous == ')' : !word && previous != '.' && previous != ':') {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("the scripting reference in the repository matches the engine") {
    HeadlessEngine engine;
    const std::string expected = writeLuaReference(engine.engine().registry());
    const std::string path = std::string(sourceFolder) + "/docs/wiki/reference/lua.md";
    newfoundland::FileSystem& files = engine.platform().files();
#ifdef _MSC_VER
#pragma warning(suppress : 4996)  // reading the environment is safe here
#endif
    if (std::getenv("MUTT_UPDATE_REFERENCE")) {
        REQUIRE(files.createFolder(std::string(sourceFolder) + "/docs/wiki/reference").ok());
        REQUIRE(files.writeAtomic(path, expected).ok());
    }
    const auto actual = files.readText(path);
    REQUIRE(actual.ok());
    INFO("Build the target mutt_update_reference to update docs/wiki/reference/lua.md");
    CHECK(*actual == expected);
}

TEST_CASE("the reference lists everything that is built in") {
    HeadlessEngine engine;
    const std::string text = writeLuaReference(engine.engine().registry());
    for (const husky::BuiltInMember& member : husky::builtInMembers()) {
        INFO(member.signature);
        CHECK(text.find("`" + std::string(member.signature) + "`") != std::string::npos);
    }
}

TEST_CASE("everything that scripts can use has a description") {
    HeadlessEngine engine;
    for (const auto& type : engine.engine().registry().types()) {
        INFO(type->name);
        CHECK_FALSE(type->description.empty());
        for (const auto& method : type->methods) {
            INFO(method.name);
            CHECK_FALSE(method.description.empty());
        }
    }
}

TEST_CASE("every function that scripts can use has a test in Lua") {
    HeadlessEngine engine;
    const std::string tests = readTests(engine.platform().files());
    std::string missing;
    for (const auto& type : engine.engine().registry().types()) {
        const std::string before = type->kind == collie::TypeKind::Service ? type->name + "." : ":";
        for (const auto& method : type->methods) {
            if (!isCalled(tests, before, method.name)) {
                missing += type->name + "." + method.name + "\n";
            }
        }
    }
    for (const husky::BuiltInMember& member : husky::builtInMembers()) {
        const std::string signature = member.signature;
        const std::size_t name = signature.find(std::string(member.name) + "(");
        if (name != std::string::npos) {
            const std::string before = name == 0 ? "" : signature[name - 1] == ':' ? ":" : signature.substr(0, name);
            if (!isCalled(tests, before, member.name)) {
                missing += signature + "\n";
            }
        }
    }
    CHECK(missing == "");
}
