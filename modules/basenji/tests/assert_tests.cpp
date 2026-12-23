#include <catch2/catch_test_macros.hpp>
#include <string>
#include <thread>

#include "mutt/basenji/assert.h"

using namespace mutt;

#if MUTT_DEV

namespace {
std::string lastCondition;
struct HandlerScope {
    basenji::AssertHandler previous =
        basenji::setAssertHandler([](const basenji::AssertInfo& info) { lastCondition = info.condition; });
    HandlerScope() { lastCondition.clear(); }
    ~HandlerScope() { basenji::setAssertHandler(previous); }
};
}  // namespace

TEST_CASE("a failed assertion calls the installed handler with its condition") {
    HandlerScope scope;
    int sum = 2;
    MUTT_ASSERT(sum == 2);
    CHECK(lastCondition.empty());
    ++sum;
    MUTT_ASSERT(sum == 2);
    CHECK(lastCondition == "sum == 2");
}

TEST_CASE("the main-thread assertion fires only on another thread") {
    HandlerScope scope;
    basenji::setMainThread();
    MUTT_ASSERT_MAIN_THREAD();
    CHECK(lastCondition.empty());
    std::thread([] { MUTT_ASSERT_MAIN_THREAD(); }).join();
    CHECK_FALSE(lastCondition.empty());
}

#else

TEST_CASE("assertions are compiled out of release builds") {
    int evaluations = 0;
    MUTT_ASSERT(++evaluations == 0);
    CHECK(evaluations == 0);
}

#endif
