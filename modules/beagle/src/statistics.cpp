#include "mutt/beagle/statistics.h"

#include <algorithm>
#include <chrono>
#include <utility>

namespace mutt::beagle {
namespace {

thread_local Statistics* current = nullptr;

double realTime() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

}  // namespace

Statistics::Statistics(std::function<double()> clock) : clock_(clock ? std::move(clock) : realTime) {}

double& Statistics::value(std::string_view name, Kind kind) {
    // There are only a few dozen, so looking at all of them is quick.
    const auto it = std::ranges::find(series_, name, &Series::name);
    if (it != series_.end()) {
        return values_[static_cast<std::size_t>(it - series_.begin())].current;
    }
    series_.push_back({std::string(name), kind});
    values_.push_back({0.0, std::vector<double>(keptFrames)});
    return values_.back().current;
}

const Statistics::Values* Statistics::find(std::string_view name) const {
    const auto it = std::ranges::find(series_, name, &Series::name);
    return it == series_.end() ? nullptr : &values_[static_cast<std::size_t>(it - series_.begin())];
}

void Statistics::endFrame() {
    for (std::size_t i = 0; i < series_.size(); ++i) {
        values_[i].frames[next_] = values_[i].current;
        if (series_[i].kind != Kind::Level) {
            values_[i].current = 0.0;
        }
    }
    next_ = (next_ + 1) % keptFrames;
    count_ = std::min(count_ + 1, keptFrames);
}

std::vector<double> Statistics::history(std::string_view name) const {
    std::vector<double> result;
    if (const Values* values = find(name)) {
        for (std::size_t i = 0; i < count_; ++i) {
            result.push_back(values->frames[(next_ + keptFrames - count_ + i) % keptFrames]);
        }
    }
    return result;
}

double Statistics::last(std::string_view name) const {
    const Values* values = find(name);
    return values && count_ > 0 ? values->frames[(next_ + keptFrames - 1) % keptFrames] : 0.0;
}

Statistics* currentStatistics() { return current; }

StatisticsScope::StatisticsScope(Statistics* statistics) : before_(std::exchange(current, statistics)) {}
StatisticsScope::~StatisticsScope() { current = before_; }

}  // namespace mutt::beagle
