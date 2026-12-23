#include <catch2/catch_test_macros.hpp>
#include <memory>

#include "mutt/basenji/result.h"

using namespace mutt;

namespace {

Result<int> parsePositive(int value) {
    if (value <= 0) {
        return Error(ErrorCode::InvalidArgument, "value must be positive");
    }
    return value;
}

Result<std::unique_ptr<int>> makeDoubled(int value) {
    MUTT_TRY_ASSIGN(const int parsed, parsePositive(value));
    return std::make_unique<int>(parsed * 2);
}

Result<void> check(int value) {
    MUTT_TRY(parsePositive(value));
    return {};
}

}  // namespace

TEST_CASE("a result holds a value or an error") {
    CHECK(parsePositive(3).value() == 3);
    CHECK(parsePositive(-1).error().code() == ErrorCode::InvalidArgument);
}

TEST_CASE("errors pass through calling functions") {
    CHECK(*makeDoubled(4).value() == 8);
    CHECK_FALSE(makeDoubled(0).ok());
    CHECK(check(1).ok());
    CHECK(check(0).error().message() == "value must be positive");
}

TEST_CASE("an error reads from the outermost context to the cause") {
    Error error(ErrorCode::NotFound, "file not found");
    error.addContext("could not load res://hero.png").addContext("could not load scene res://level1.scene");
    CHECK(error.text() ==
          "could not load scene res://level1.scene: could not load res://hero.png: file not found");
}
