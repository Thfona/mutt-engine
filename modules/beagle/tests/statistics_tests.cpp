#include "mutt/beagle/statistics.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <thread>

using namespace mutt;
using beagle::Statistics;
using beagle::StatisticsScope;
using Catch::Approx;

TEST_CASE("values are added up within a frame, and levels stay") {
    Statistics statistics;
    statistics.add("drawCalls", 2);
    statistics.add("drawCalls", 3);
    statistics.set("objects", 7);
    CHECK(statistics.last("drawCalls") == 0);  // the frame is not over
    statistics.endFrame();
    CHECK(statistics.last("drawCalls") == 5);
    CHECK(statistics.last("objects") == 7);

    statistics.endFrame();
    CHECK(statistics.last("drawCalls") == 0);
    CHECK(statistics.last("objects") == 7);
    CHECK(statistics.history("drawCalls") == std::vector<double>{5, 0});
    CHECK(statistics.history("unknown").empty());
}

TEST_CASE("the last 600 frames are kept") {
    Statistics statistics;
    for (int i = 0; i < 1000; ++i) {
        statistics.add("frame", i);
        statistics.endFrame();
    }
    const std::vector<double> history = statistics.history("frame");
    REQUIRE(history.size() == 600);
    CHECK(history.front() == 400);
    CHECK(history.back() == 999);
}

TEST_CASE("a value that appears late is zero in the frames before") {
    Statistics statistics;
    statistics.endFrame();
    statistics.add("late", 1);
    statistics.endFrame();
    CHECK(statistics.history("late") == std::vector<double>{0, 1});
}

TEST_CASE("the time of a block is measured with the clock of the statistics") {
    double time = 10.0;
    Statistics statistics([&] { return time; });
    const StatisticsScope scope(&statistics);
    for (int i = 0; i < 2; ++i) {
        const beagle::StatisticsTimer timer("work");
        time += 0.25;
    }
    statistics.endFrame();
    CHECK(statistics.last("work") == Approx(0.5));
}

TEST_CASE("the innermost scope gets the numbers, and other threads none") {
    Statistics outer;
    Statistics inner;
    int evaluated = 0;
    [[maybe_unused]] const auto one = [&] { return ++evaluated; };
    MUTT_STAT_COUNT("count", one());  // nobody wants to know
    {
        const StatisticsScope outerScope(&outer);
        MUTT_STAT_COUNT("count", 1);
        {
            const StatisticsScope innerScope(&inner);
            MUTT_STAT_COUNT("count", 10);
            MUTT_STAT_LEVEL("level", 4);
            MUTT_STAT_SECONDS("time", 0.5);
        }
        {
            const StatisticsScope none(nullptr);
            MUTT_STAT_COUNT("count", 100);
        }
        std::thread([] { MUTT_STAT_COUNT("count", 1000); }).join();
        MUTT_STAT_COUNT("count", 1);
    }
    outer.endFrame();
    inner.endFrame();
    CHECK(evaluated == 0);
    CHECK(outer.last("count") == (MUTT_DEV ? 2 : 0));
    CHECK(inner.last("count") == (MUTT_DEV ? 10 : 0));
    CHECK(inner.last("level") == (MUTT_DEV ? 4 : 0));
    CHECK(inner.last("time") == Approx(MUTT_DEV ? 0.5 : 0));
}
