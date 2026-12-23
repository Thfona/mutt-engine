#include "mutt/shepherd/preferences.h"

#include <catch2/catch_test_macros.hpp>
#include <filesystem>

#include "mutt/basenji/id.h"

using namespace mutt;
using namespace mutt::shepherd;
using Parts = std::vector<std::string>;

TEST_CASE("preferences are kept between sessions") {
    const auto folder = std::filesystem::temp_directory_path() / ("mutt-preferences-" + Id64::random().toString());
    std::filesystem::create_directories(folder);
    const newfoundland::FileSystem files;
    const std::string path = folder.generic_string();
    CHECK(loadPreferences(files, path) == Preferences{});
    const Preferences changed{.scriptCommand = "code -g {file}:{line}", .scriptTimeLimit = 0.5f, .recoveryInterval = 90.0f};
    REQUIRE(savePreferences(files, path, changed).ok());
    CHECK(loadPreferences(files, path) == changed);
    REQUIRE(files.writeAtomic(path + "/preferences.json", std::string_view("{ broken")).ok());
    CHECK(loadPreferences(files, path) == Preferences{});
    std::filesystem::remove_all(folder);
}

TEST_CASE("a command is split into its parts before the file name is filled in") {
    CHECK(commandFor("code -g {file}:{line}", "C:/my game/a \"b\".lua", 12) ==
          Parts{"code", "-g", "C:/my game/a \"b\".lua:12"});
    CHECK(commandFor("\"C:/Program Files/edit.exe\"  --line={line}", "a.lua", 0) ==
          Parts{"C:/Program Files/edit.exe", "--line=1", "a.lua"});
    CHECK(commandFor("edit {file}", "{line}.lua", 3) == Parts{"edit", "{line}.lua"});
    CHECK(commandFor("  ", "a.lua", 1).empty());
}
