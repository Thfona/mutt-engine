#include "mutt/basenji/jobs.h"

#include <algorithm>
#include <array>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

namespace mutt::basenji {
namespace {

constexpr std::size_t priorityCount = 3;
constexpr int diskThreads = 2;

thread_local bool insideJob = false;

}  // namespace

namespace detail {

struct JobQueues {
    using Lane = std::array<std::deque<std::shared_ptr<JobState>>, priorityCount>;

    std::mutex mutex;
    std::array<Lane, 2> lanes;  // for each JobKind
    std::array<std::condition_variable, 2> added;
    std::condition_variable finished;
    std::vector<std::shared_ptr<JobState>> done;
    bool stopping = false;

    // The mutex must be locked.
    std::shared_ptr<JobState> next(Lane& lane) {
        for (auto& queue : lane) {
            if (!queue.empty()) {
                auto job = std::move(queue.front());
                queue.pop_front();
                return job;
            }
        }
        return nullptr;
    }

    // Runs the job, unless another thread has claimed it already. Returns whether it did.
    bool run(JobState& job) {
        auto expected = JobState::Status::Waiting;
        if (!job.status.compare_exchange_strong(expected, JobState::Status::Running)) {
            return false;
        }
        if (!job.cancelled.load()) {
            JobContext context(job.cancelled);
            const bool before = std::exchange(insideJob, true);
            job.run(context);
            insideJob = before;
        }
        {
            const std::lock_guard lock(mutex);
            job.status.store(JobState::Status::Done);
        }
        finished.notify_all();
        return true;
    }

    void work(JobKind kind) {
        const auto index = static_cast<std::size_t>(kind);
        std::unique_lock lock(mutex);
        for (;;) {
            added[index].wait(lock, [&] {
                return stopping || std::ranges::any_of(lanes[index], [](const auto& queue) { return !queue.empty(); });
            });
            if (stopping) {
                return;
            }
            auto job = next(lanes[index]);
            lock.unlock();
            const bool ran = run(*job);
            lock.lock();
            if (ran) {
                done.push_back(std::move(job));
            }
        }
    }
};

void waitFor(const std::weak_ptr<JobQueues>& weak, JobState& job) {
    MUTT_ASSERT_MSG(!insideJob, "a job must not wait for another one");
    // Without the system, no job is waiting or running.
    if (const auto queues = weak.lock(); queues && !queues->run(job)) {
        std::unique_lock lock(queues->mutex);
        queues->finished.wait(lock, [&] { return job.status.load() == JobState::Status::Done; });
    }
}

void pollAgain(const std::weak_ptr<JobQueues>& weak, std::shared_ptr<JobState> job) {
    if (const auto queues = weak.lock()) {
        const std::lock_guard lock(queues->mutex);
        queues->done.push_back(std::move(job));
    }
}

Error jobFailure(const char* what) {
    return {ErrorCode::Unavailable, std::string("the job failed: ") + what};
}

}  // namespace detail

struct JobThreads : detail::JobQueues {
    std::vector<std::thread> threads;
};

int JobSystem::defaultWorkers() {
    return std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 1, 1, 8);
}

JobSystem::JobSystem(int workers) : workers_(std::max(workers, 0)) {
    auto queues = std::make_shared<JobThreads>();
    queues_ = queues;
    if (workers_ > 0) {
        for (int i = 0; i < workers_; ++i) {
            queues->threads.emplace_back([raw = queues.get()] { raw->work(JobKind::Compute); });
        }
        for (int i = 0; i < diskThreads; ++i) {
            queues->threads.emplace_back([raw = queues.get()] { raw->work(JobKind::Disk); });
        }
    }
}

JobSystem::~JobSystem() {
    {
        const std::lock_guard lock(queues_->mutex);
        queues_->stopping = true;
        for (auto& lane : queues_->lanes) {
            for (auto& queue : lane) {
                for (const auto& job : queue) {
                    job->cancelled.store(true);
                }
                queue.clear();
            }
        }
    }
    for (auto& condition : queues_->added) {
        condition.notify_all();
    }
    for (std::thread& thread : static_cast<JobThreads&>(*queues_).threads) {
        thread.join();
    }
}

void JobSystem::add(std::shared_ptr<detail::JobState> job, Priority priority, JobKind kind) {
    const auto index = static_cast<std::size_t>(kind);
    {
        const std::lock_guard lock(queues_->mutex);
        queues_->lanes[index][static_cast<std::size_t>(priority)].push_back(std::move(job));
    }
    queues_->added[index].notify_one();
}

void JobSystem::poll() {
    MUTT_ASSERT_MAIN_THREAD();
    if (workers_ == 0) {
        // Only what is there now. What these jobs lead to follows in the next call, as it would with threads.
        std::vector<std::shared_ptr<detail::JobState>> jobs;
        {
            const std::lock_guard lock(queues_->mutex);
            for (auto kind : {JobKind::Disk, JobKind::Compute}) {
                while (auto job = queues_->next(queues_->lanes[static_cast<std::size_t>(kind)])) {
                    jobs.push_back(std::move(job));
                }
            }
        }
        for (auto& job : jobs) {
            if (queues_->run(*job)) {
                const std::lock_guard lock(queues_->mutex);
                queues_->done.push_back(std::move(job));
            }
        }
    }
    std::vector<std::shared_ptr<detail::JobState>> done;
    {
        const std::lock_guard lock(queues_->mutex);
        done.swap(queues_->done);
    }
    for (const auto& job : done) {
        job->deliver();
    }
}

}  // namespace mutt::basenji
