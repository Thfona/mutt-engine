#pragma once

#include <atomic>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>

#include "mutt/basenji/assert.h"
#include "mutt/basenji/result.h"

// Background work. See docs/specs/basenji.md §4.1.

namespace mutt::basenji {

enum class Priority { High, Normal, Low };

// Jobs that wait for the disk have threads of their own, so that they do not hold up calculations.
enum class JobKind { Compute, Disk };

// Passed to the function of a job.
class JobContext {
public:
    explicit JobContext(const std::atomic<bool>& cancelled) : cancelled_(cancelled) {}
    // A long job checks this now and then, and returns early.
    bool cancelled() const { return cancelled_.load(std::memory_order_relaxed); }

private:
    const std::atomic<bool>& cancelled_;
};

// Base or member of what receives results. Jobs do not call back once it is destroyed.
class JobOwner {
public:
    JobOwner() = default;
    // Results belong to one object, so a copy gets none.
    JobOwner(const JobOwner&) {}
    JobOwner& operator=(const JobOwner&) { return *this; }

private:
    template <class T>
    friend class Job;
    std::shared_ptr<char> alive_ = std::make_shared<char>();
};

namespace detail {

// What the threads know about a job. The function and the result belong to whoever has claimed the job until it is done.
class JobState {
public:
    enum class Status { Waiting, Running, Done };

    virtual ~JobState() = default;
    virtual void run(JobContext& context) noexcept = 0;
    // Main thread. Calls the function given to then, if there is one.
    virtual void deliver() = 0;

    std::atomic<Status> status{Status::Waiting};
    std::atomic<bool> cancelled{false};
    // Main thread only: the job has been through poll, so a function that is added later needs another turn.
    bool polled = false;
};

struct JobQueues;
void waitFor(const std::weak_ptr<JobQueues>& queues, JobState& job);
void pollAgain(const std::weak_ptr<JobQueues>& queues, std::shared_ptr<JobState> job);
Error jobFailure(const char* what);

template <class T, class Function>
class TypedJobState;

template <class T>
class ResultState : public JobState {
public:
    std::optional<Result<T>> result;
    std::function<void(Result<T>)> then;
    std::weak_ptr<char> owner;

    void deliver() override {
        polled = true;
        if (!then || cancelled.load() || !result) {
            return;
        }
        const auto function = std::exchange(then, nullptr);
        if (!owner.expired()) {
            Result<T> value = std::move(*result);
            result.reset();
            function(std::move(value));
        }
    }
};

template <class T, class Function>
class TypedJobState final : public ResultState<T> {
public:
    explicit TypedJobState(Function function) : function_(std::move(function)) {}

    void run(JobContext& context) noexcept override {
        try {
            this->result.emplace((*function_)(context));
        } catch (const std::exception& error) {
            this->result.emplace(jobFailure(error.what()));
        } catch (...) {
            this->result.emplace(jobFailure("unknown exception"));
        }
        // What the function holds, such as the bytes of a file, is not needed any more.
        function_.reset();
    }

private:
    std::optional<Function> function_;
};

}  // namespace detail

// A job that was submitted. Destroying this neither cancels the job nor its function given to then. Main thread only.
template <class T>
class Job {
public:
    Job() = default;

    explicit operator bool() const { return state_ != nullptr; }
    bool isDone() const { return state_ && state_->status.load() == detail::JobState::Status::Done; }

    // Calls the function with the result on the main thread, in JobSystem::poll. Not if the job is cancelled, or if the
    // owner no longer exists.
    void then(const JobOwner& owner, std::function<void(Result<T>)> function) {
        MUTT_ASSERT_MAIN_THREAD();
        MUTT_ASSERT(state_);
        state_->owner = owner.alive_;
        state_->then = std::move(function);
        if (state_->polled) {
            detail::pollAgain(queues_, state_);
        }
    }

    // Prevents the job from starting. If it is running already, it can stop early, and its result is not used.
    void cancel() {
        if (state_) {
            state_->cancelled.store(true);
        }
    }

    // Returns the result once the job is done, and calls nothing else. Runs the job on this thread if it has not started.
    // Not allowed inside another job. Can be called once.
    Result<T> wait() {
        MUTT_ASSERT_MAIN_THREAD();
        MUTT_ASSERT(state_);
        const auto state = std::exchange(state_, nullptr);
        state->then = nullptr;
        if (!state->cancelled.load()) {
            detail::waitFor(queues_, *state);
        }
        if (state->cancelled.load() || !state->result) {
            return Error(ErrorCode::Unavailable, "the job was cancelled");
        }
        return std::move(*state->result);
    }

private:
    friend class JobSystem;
    Job(std::shared_ptr<detail::ResultState<T>> state, std::weak_ptr<detail::JobQueues> queues)
        : state_(std::move(state)), queues_(std::move(queues)) {}

    std::shared_ptr<detail::ResultState<T>> state_;
    std::weak_ptr<detail::JobQueues> queues_;
};

// Runs jobs on threads of its own. Everything but the functions of the jobs belongs to the main thread. Jobs never receive
// a World, a GameObject, or a Component.
class JobSystem {
public:
    // One thread fewer than the hardware has, from 1 to 8.
    static int defaultWorkers();

    // Without workers, jobs run in poll on the main thread, in the same order every time.
    explicit JobSystem(int workers = defaultWorkers());
    // Cancels jobs that have not started, and waits for the others.
    ~JobSystem();
    JobSystem(const JobSystem&) = delete;
    JobSystem& operator=(const JobSystem&) = delete;

    int workers() const { return workers_; }

    // The function takes a JobContext& and returns a Result<T>.
    template <class Function>
    auto submit(Priority priority, Function function, JobKind kind = JobKind::Compute) {
        using T = typename std::invoke_result_t<Function&, JobContext&>::ValueType;
        auto state = std::make_shared<detail::TypedJobState<T, Function>>(std::move(function));
        add(state, priority, kind);
        return Job<T>(state, queues_);
    }

    // Hands results to the functions given to Job::then. Greyhound calls it at the start of step 1.
    void poll();

private:
    void add(std::shared_ptr<detail::JobState> job, Priority priority, JobKind kind);

    int workers_;
    std::shared_ptr<detail::JobQueues> queues_;
};

}  // namespace mutt::basenji
