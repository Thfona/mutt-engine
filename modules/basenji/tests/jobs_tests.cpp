#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <latch>
#include <numeric>
#include <optional>
#include <stdexcept>
#include <thread>
#include <vector>

#include "mutt/basenji/jobs.h"

using namespace mutt;

namespace {

// Hands out results until the condition is true.
template <class Condition>
bool pollUntil(JobSystem& jobs, Condition condition) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (!condition()) {
        if (std::chrono::steady_clock::now() > end) {
            return false;
        }
        jobs.poll();
        std::this_thread::yield();
    }
    return true;
}

}  // namespace

TEST_CASE("ten thousand small jobs all finish, and their results arrive on the main thread") {
    setMainThread();
    JobSystem jobs(4);
    const JobOwner owner;
    std::vector<int> results(10'000, 0);
    std::size_t finished = 0;
    bool alwaysMain = true;
    for (int i = 0; i < 10'000; ++i) {
        const JobKind kind = i % 3 == 0 ? JobKind::Disk : JobKind::Compute;
        jobs.submit(static_cast<Priority>(i % 3), [i](JobContext&) { return Result<int>(i * 2); }, kind)
            .then(owner, [&, i](const Result<int>& result) {
                results[static_cast<std::size_t>(i)] = *result;
                alwaysMain = alwaysMain && isMainThread();
                ++finished;
            });
    }

    REQUIRE(pollUntil(jobs, [&] { return finished == results.size(); }));

    CHECK(alwaysMain);
    CHECK(std::accumulate(results.begin(), results.end(), 0LL) == 99'990'000);
}

TEST_CASE("without workers, jobs run in a fixed order when results are handed out") {
    setMainThread();
    JobSystem jobs(0);
    std::vector<int> order;
    const auto add = [&](Priority priority, int number) {
        jobs.submit(priority, [&order, number](JobContext&) {
            order.push_back(number);
            return Result<void>();
        });
    };
    add(Priority::Low, 5);
    add(Priority::Normal, 3);
    add(Priority::High, 1);
    add(Priority::Normal, 4);
    add(Priority::High, 2);
    CHECK(order.empty());

    jobs.poll();

    CHECK(order == std::vector{1, 2, 3, 4, 5});
}

TEST_CASE("a cancelled job does not start and never calls back") {
    setMainThread();
    JobSystem jobs(0);
    const JobOwner owner;
    int started = 0;
    int called = 0;
    auto job = jobs.submit(Priority::Normal, [&](JobContext&) { return Result<int>(++started); });
    job.then(owner, [&](const Result<int>&) { ++called; });

    job.cancel();
    jobs.poll();

    CHECK(started == 0);
    CHECK(called == 0);
    CHECK_FALSE(job.wait().ok());
}

TEST_CASE("a job that is running can stop early, and its result is not used") {
    setMainThread();
    JobSystem jobs(1);
    const JobOwner owner;
    std::latch running(1);
    int called = 0;
    auto job = jobs.submit(Priority::Normal, [&](JobContext& context) {
        running.count_down();
        while (!context.cancelled()) {
            std::this_thread::yield();
        }
        return Result<int>(1);
    });
    job.then(owner, [&](const Result<int>&) { ++called; });
    running.wait();

    job.cancel();

    REQUIRE(pollUntil(jobs, [&] { return job.isDone(); }));
    jobs.poll();
    CHECK(called == 0);
}

TEST_CASE("results are not given to an owner that is gone") {
    setMainThread();
    JobSystem jobs(0);
    int called = 0;
    {
        const JobOwner owner;
        jobs.submit(Priority::Normal, [](JobContext&) { return Result<int>(1); }).then(owner, [&](const Result<int>&) {
            ++called;
        });
    }
    jobs.poll();
    CHECK(called == 0);
}

TEST_CASE("the main thread can wait for a job, whether it has started or not") {
    setMainThread();
    JobSystem none(0);
    CHECK(*none.submit(Priority::Low, [](JobContext&) { return Result<int>(7); }).wait() == 7);

    JobSystem one(1);
    std::latch running(1);
    auto slow = one.submit(Priority::Normal, [&](JobContext&) {
        running.count_down();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        return Result<int>(1);
    });
    auto behind = one.submit(Priority::Normal, [](JobContext&) { return Result<int>(2); });
    running.wait();
    CHECK(*behind.wait() == 2);
    CHECK(*slow.wait() == 1);
}

TEST_CASE("a function that is added after a job has finished is still called") {
    setMainThread();
    JobSystem jobs(0);
    const JobOwner owner;
    auto job = jobs.submit(Priority::Normal, [](JobContext&) { return Result<int>(3); });
    jobs.poll();
    REQUIRE(job.isDone());
    int result = 0;
    job.then(owner, [&](const Result<int>& value) { result = *value; });
    CHECK(result == 0);
    jobs.poll();
    CHECK(result == 3);
}

TEST_CASE("a job that fails or throws gives an error") {
    setMainThread();
    JobSystem jobs(1);
    const auto failed = jobs.submit(Priority::Normal, [](JobContext&) {
        return Result<int>(Error(ErrorCode::InvalidData, "no image"));
    }).wait();
    CHECK(failed.error().text() == "no image");
    const auto thrown = jobs.submit(Priority::Normal, [](JobContext&) -> Result<int> {
        throw std::runtime_error("too large");
    }).wait();
    CHECK(thrown.error().text() == "the job failed: too large");
}

TEST_CASE("closing the system cancels waiting jobs and finishes running ones") {
    setMainThread();
    std::atomic<int> finished = 0;
    Job<int> waiting;
    {
        JobSystem jobs(1);
        std::latch running(1);
        jobs.submit(Priority::Normal, [&](JobContext&) {
            running.count_down();
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            return Result<int>(++finished);
        });
        waiting = jobs.submit(Priority::Normal, [&](JobContext&) { return Result<int>(++finished); });
        running.wait();
    }
    CHECK(finished == 1);
    CHECK_FALSE(waiting.wait().ok());
}

#if MUTT_DEV

TEST_CASE("waiting for a job inside another one is refused") {
    setMainThread();
    const AssertHandler before = setAssertHandler([](const AssertInfo& info) {
        throw std::logic_error(std::string(info.message));
    });
    JobSystem jobs(0);
    auto inner = jobs.submit(Priority::Normal, [](JobContext&) { return Result<int>(1); });
    const auto outer = jobs.submit(Priority::High, [&](JobContext&) { return inner.wait(); }).wait();
    setAssertHandler(before);
    REQUIRE_FALSE(outer.ok());
    CHECK(outer.error().text().find("must not wait") != std::string::npos);
}

#endif
