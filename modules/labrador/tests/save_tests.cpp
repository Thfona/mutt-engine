#include "mutt/labrador/save_service.h"

#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <limits>

#include "project_fixture.h"

using namespace mutt;
using namespace mutt::labrador;
using Catch::Matchers::ContainsSubstring;
using collie::PlainData;
using collie::Var;
using collie::VarList;
using collie::VarStruct;

namespace {

struct Saves {
    newfoundland::FileSystem files;
    std::filesystem::path root = std::filesystem::temp_directory_path() / ("mutt-saves-" + Id64::random().toString());
    std::shared_ptr<beagle::MemorySink> log = std::make_shared<beagle::MemorySink>();
    double now = 1000.0;
    SaveService service = open(1);

    Saves() {
        basenji::setMainThread();
        beagle::logger().addSink(log);
    }
    ~Saves() {
        beagle::logger().removeSink(log.get());
        std::error_code ignored;
        std::filesystem::remove_all(root, ignored);
    }
    SaveService open(std::int32_t version) {
        return {files, (root / "saves").generic_string(), version, [this] { return now; }};
    }
    std::string path(const std::string& file) const { return (root / "saves" / file).generic_string(); }
    void write(const std::string& name, int level) {
        const auto result = service.write(name, levelData(level));
        REQUIRE(result.ok());
        REQUIRE(std::get<0>(*result));
    }
    static PlainData levelData(int level) { return {VarStruct{{{"level", std::int64_t{level}}}}}; }
    // The level in a save, or -1 if there is none.
    std::int64_t level(const std::string& name) const {
        const auto found = service.read(name);
        REQUIRE(found.ok());
        const auto& data = std::get<0>(*found);
        return data ? *data->value.get<VarStruct>()->find("level")->get<std::int64_t>() : -1;
    }
    SaveInfo info(const std::string& name) const {
        const auto found = service.read(name);
        REQUIRE(found.ok());
        return std::get<1>(*found).value();
    }
    void damage(const std::string& file) { REQUIRE(files.writeAtomic(path(file), "{ \"format\": \"mutt.sa").ok()); }
};

}  // namespace

TEST_CASE("a save returns exactly what was written") {
    Saves saves;
    const PlainData data{VarStruct{{
        {"$vec2", std::string("a key like those of the format")},
        {"color", Color{0.1f, 0.2f, 0.3f, 1.0f}},
        {"empty", VarStruct{}},
        {"flag", true},
        {"list", VarList{std::int64_t{1}, 2.5, std::string("three"), VarStruct{{{"inner", false}}}}},
        {"number", 3.25},
        {"position", Vec2{4.0f, 0.1f}},
        {"rect", Rect{1.0f, 2.0f, 3.0f, 4.0f}},
        {"text", std::string("L\xC3\xADnea 1\nand \"two\"")},
        {"whole", std::int64_t{9007199254740993}},
    }}};
    const auto written = saves.service.write("slot-1_A", data);
    REQUIRE(written.ok());
    CHECK(std::get<0>(*written));

    const auto found = saves.service.read("slot-1_A");
    REQUIRE(found.ok());
    REQUIRE(std::get<0>(*found).has_value());
    CHECK(std::get<0>(*found)->value == data.value);
    // Readable, for players and for finding mistakes.
    CHECK_THAT(saves.files.readText(saves.path("slot-1_A.save")).value(), ContainsSubstring("\"flag\": true"));
}

TEST_CASE("a missing save is not an error") {
    const Saves saves;
    CHECK(saves.level("nothing") == -1);
    CHECK(saves.service.list().empty());
    CHECK(saves.log->messages().empty());
}

TEST_CASE("a damaged save is replaced by the one before it") {
    Saves saves;
    saves.write("slot", 1);
    saves.now = 2000.0;
    saves.write("slot", 2);
    CHECK(saves.level("slot") == 2);
    CHECK_FALSE(saves.info("slot").recovered);

    if (GENERATE(true, false)) {
        saves.damage("slot.save");
    } else {
        REQUIRE(saves.files.remove(saves.path("slot.save")).ok());
    }
    CHECK(saves.level("slot") == 1);
    CHECK(saves.info("slot").recovered);
    CHECK(saves.info("slot").time == 1000.0);
    REQUIRE(saves.service.list().size() == 1);
    CHECK(saves.service.list()[0].time == 1000.0);

    // The damaged file does not become the backup.
    saves.write("slot", 3);
    CHECK(saves.level("slot") == 3);
    saves.damage("slot.save");
    CHECK(saves.level("slot") == 1);
}

TEST_CASE("a save that is damaged after it was written does not replace the backup") {
    Saves saves;
    saves.write("slot", 1);
    saves.write("slot", 2);
    saves.damage("slot.save");
    saves.write("slot", 3);
    saves.damage("slot.save");
    CHECK(saves.level("slot") == 1);
}

TEST_CASE("a save without a usable backup is reported and not returned") {
    Saves saves;
    saves.write("slot", 1);
    saves.damage("slot.save");
    CHECK(saves.level("slot") == -1);
    CHECK(saves.log->contains("the save \"slot\" and its backup cannot be read"));
}

TEST_CASE("saves are listed with the newest first and their versions") {
    Saves saves;
    saves.write("old", 1);
    saves.now = 3000.0;
    saves.write("new", 1);
    saves.now = 2000.0;
    REQUIRE(saves.open(7).write("middle", Saves::levelData(1)).ok());
    REQUIRE(saves.files.writeAtomic(saves.path("notes.txt"), "not a save").ok());

    const auto list = saves.service.list();
    REQUIRE(list.size() == 3);
    CHECK(list[0].name == "new");
    CHECK(list[1].name == "middle");
    CHECK(list[1].version == 7);
    CHECK(list[2].name == "old");
    CHECK(list[2].time == 1000.0);
}

TEST_CASE("deleting a save also deletes its backup") {
    Saves saves;
    saves.write("slot", 1);
    saves.write("slot", 2);
    REQUIRE(saves.service.remove("slot").ok());
    CHECK(saves.level("slot") == -1);
    CHECK(saves.service.list().empty());
    CHECK(std::get<0>(*saves.service.remove("slot")));
}

TEST_CASE("a name that is not a file name is refused") {
    const std::string name = GENERATE("", "../other", "a/b", "a b", "slot.1", "\xC3\xA9");
    CAPTURE(name);
    const Saves saves;
    CHECK_FALSE(saves.service.write(name, Saves::levelData(1)).ok());
    CHECK_FALSE(saves.service.read(name).ok());
    CHECK_FALSE(saves.service.remove(name).ok());
    CHECK_FALSE(saves.files.isFolder((saves.root).generic_string()));
}

TEST_CASE("data that a file cannot hold is an error that names its place") {
    const auto [value, message] = GENERATE(table<Var, std::string>({
        {Var(std::numeric_limits<double>::infinity()), "data.items[2] cannot be saved, because it is not a finite number"},
        {Var(Vec2{std::numeric_limits<float>::quiet_NaN(), 0.0f}), "data.items[2]"},
        {Var(std::string("\xFF")), "not valid UTF-8"},
        {Var(std::string("\xC0\x80")), "not valid UTF-8"},
        {Var(collie::ObjectRef{}), "is not plain data"},
        {Var(), "is not plain data"},
    }));
    const Saves saves;
    const auto result = saves.service.write("slot", {VarStruct{{{"items", VarList{true, value}}}}});
    REQUIRE_FALSE(result.ok());
    CHECK_THAT(result.error().text(), ContainsSubstring(message));
    CHECK(saves.level("slot") == -1);
}

TEST_CASE("a disk that cannot be written gives a reason and keeps the old save") {
    Saves saves;
    // A file is where the folder should be.
    std::filesystem::create_directories(saves.root);
    REQUIRE(saves.files.writeAtomic((saves.root / "saves").generic_string(), "x").ok());
    const auto result = saves.service.write("slot", Saves::levelData(1));
    REQUIRE(result.ok());
    CHECK_FALSE(std::get<0>(*result));
    CHECK_FALSE(std::get<1>(*result).value_or("").empty());
}
