#include <catch2/catch_test_macros.hpp>

#include "mutt/collie/migrations.h"

using namespace mutt;
using namespace mutt::collie;

namespace {

Migrations steps() {
    Migrations migrations;
    migrations.add("test", 2, [](Value& file) -> Result<void> {
        // Version 3 has a list of names.
        const Value name = *file.asObject()->find("name");
        file.asObject()->erase("name");
        file.asObject()->set("names", Array{name});
        return {};
    });
    migrations.add("test", 1, [](Value& file) -> Result<void> {
        // Version 2 calls the title a name.
        const Value* title = file.asObject()->find("title");
        if (!title) {
            return Error(ErrorCode::InvalidData, "there is no title");
        }
        file.asObject()->set("name", Value(*title));
        file.asObject()->erase("title");
        return {};
    });
    return migrations;
}

}  // namespace

TEST_CASE("a file from an old version passes through every step in order") {
    const Migrations migrations = steps();
    int saved = 0;

    const auto file = parseFile(R"({"format": "test", "version": 1, "title": "a"})", "test", 3, &migrations, &saved);

    REQUIRE(file.ok());
    CHECK(*file->find("names")->asArray()->at(0).asString() == "a");
    CHECK(*file->find("version")->asInt() == 3);
    CHECK(saved == 1);
}

TEST_CASE("a file from a version in between passes through the remaining steps") {
    const Migrations migrations = steps();
    const auto file = parseFile(R"({"format": "test", "version": 2, "name": "b"})", "test", 3, &migrations);
    REQUIRE(file.ok());
    CHECK(*file->find("names")->asArray()->at(0).asString() == "b");
}

TEST_CASE("a migration that fails gives an error that names the versions") {
    const Migrations migrations = steps();
    const auto file = parseFile(R"({"format": "test", "version": 1})", "test", 3, &migrations);
    REQUIRE_FALSE(file.ok());
    CHECK(file.error().text() == "could not convert the file from version 1 to 2: there is no title");
}

TEST_CASE("a version without a migration is refused, and so is one from the future") {
    const Migrations migrations = steps();
    const auto old = parseFile(R"({"format": "test", "version": 0})", "test", 3, &migrations);
    REQUIRE_FALSE(old.ok());
    CHECK(old.error().code() == ErrorCode::UnsupportedVersion);
    const auto future = parseFile(R"({"format": "test", "version": 4})", "test", 3, &migrations);
    REQUIRE_FALSE(future.ok());
    CHECK(future.error().code() == ErrorCode::UnsupportedVersion);
}

TEST_CASE("several modules can convert their own data for the same version") {
    Migrations migrations = steps();
    migrations.add("test", 1, [](Value& file) -> Result<void> {
        file.asObject()->set("other", file.asObject()->contains("name"));
        return {};
    });
    const auto file = parseFile(R"({"format": "test", "version": 1, "title": "a"})", "test", 3, &migrations);
    REQUIRE(file.ok());
    CHECK(*file->find("other")->asBool());
}
