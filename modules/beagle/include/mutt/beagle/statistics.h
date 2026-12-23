#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

// Numbers about each frame. See docs/specs/beagle.md §3.1.

namespace mutt::beagle {

// Collects the values of every frame and keeps the last ones. Whoever wants numbers owns one and opens a StatisticsScope,
// so a running game and the editor around it do not mix. Used by one thread.
class Statistics {
public:
    static constexpr std::size_t keptFrames = 600;
    enum class Kind {
        Time,   // seconds, added up in every frame
        Count,  // added up in every frame
        Level,  // the last value stays until there is another one
    };

    // The clock returns seconds. By default, it is the real one.
    explicit Statistics(std::function<double()> clock = {});

    double now() const { return clock_(); }
    void add(std::string_view name, double amount) { value(name, Kind::Count) += amount; }
    void addTime(std::string_view name, double seconds) { value(name, Kind::Time) += seconds; }
    void set(std::string_view name, double level) { value(name, Kind::Level) = level; }
    // Keeps what was collected since the last call as one frame.
    void endFrame();

    struct Series {
        std::string name;
        Kind kind = Kind::Count;
    };
    // In the order in which they were seen first.
    const std::vector<Series>& series() const { return series_; }
    // How many frames are kept at the moment.
    std::size_t frameCount() const { return count_; }
    // From the oldest frame to the newest. Zero for frames before the first value, and empty for an unknown name.
    std::vector<double> history(std::string_view name) const;
    // Of the newest frame. Zero if there is none.
    double last(std::string_view name) const;

private:
    struct Values {
        double current = 0.0;
        std::vector<double> frames;  // a ring
    };
    double& value(std::string_view name, Kind kind);
    const Values* find(std::string_view name) const;

    std::function<double()> clock_;
    std::vector<Series> series_;
    std::vector<Values> values_;  // in the same order
    std::size_t next_ = 0;        // where the next frame goes
    std::size_t count_ = 0;
};

// Where the macros below count on this thread. nullptr if nobody wants to know.
Statistics* currentStatistics();

// Lets the macros count somewhere until its end. nullptr counts nothing.
class StatisticsScope {
public:
    explicit StatisticsScope(Statistics* statistics);
    ~StatisticsScope();
    StatisticsScope(const StatisticsScope&) = delete;
    StatisticsScope& operator=(const StatisticsScope&) = delete;

private:
    Statistics* before_;
};

// Measures the time until its end. The name must live as long.
class StatisticsTimer {
public:
    explicit StatisticsTimer(std::string_view name)
        : statistics_(currentStatistics()), name_(name), start_(statistics_ ? statistics_->now() : 0.0) {}
    ~StatisticsTimer() {
        if (statistics_) {
            statistics_->addTime(name_, statistics_->now() - start_);
        }
    }
    StatisticsTimer(const StatisticsTimer&) = delete;
    StatisticsTimer& operator=(const StatisticsTimer&) = delete;

private:
    Statistics* statistics_;
    std::string_view name_;
    double start_;
};

}  // namespace mutt::beagle

// Names begin with the module, such as "dalmatian/drawCalls". In release builds, these do nothing and do not even look at
// their arguments.
#if MUTT_DEV
#define MUTT_STAT_JOIN2(a, b) a##b
#define MUTT_STAT_JOIN(a, b) MUTT_STAT_JOIN2(a, b)
// Adds to the number of this frame.
#define MUTT_STAT_COUNT(name, amount)                                                    \
    do {                                                                                 \
        if (auto* const muttStatistics = ::mutt::beagle::currentStatistics()) {          \
            muttStatistics->add(name, static_cast<double>(amount));                      \
        }                                                                                \
    } while (false)
// Sets something that has a value at all times, such as a number of objects.
#define MUTT_STAT_LEVEL(name, level)                                                     \
    do {                                                                                 \
        if (auto* const muttStatistics = ::mutt::beagle::currentStatistics()) {          \
            muttStatistics->set(name, static_cast<double>(level));                       \
        }                                                                                \
    } while (false)
// Adds the time until the end of the block.
#define MUTT_STAT_TIME(name) const ::mutt::beagle::StatisticsTimer MUTT_STAT_JOIN(muttTimer, __LINE__)(name)
// Adds a time that was measured elsewhere.
#define MUTT_STAT_SECONDS(name, seconds)                                                 \
    do {                                                                                 \
        if (auto* const muttStatistics = ::mutt::beagle::currentStatistics()) {          \
            muttStatistics->addTime(name, static_cast<double>(seconds));                 \
        }                                                                                \
    } while (false)
#else
#define MUTT_STAT_COUNT(name, amount) static_cast<void>(0)
#define MUTT_STAT_LEVEL(name, level) static_cast<void>(0)
#define MUTT_STAT_TIME(name) static_cast<void>(0)
#define MUTT_STAT_SECONDS(name, seconds) static_cast<void>(0)
#endif
