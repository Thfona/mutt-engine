#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "mutt/beagle/statistics.h"

namespace mutt::shepherd {

// One line of the Stats panel.
struct StatisticRow {
    std::string name;   // in the statistics
    std::string label;  // for people
    bool isPhase = false;
    // Of the newest frame, of the last 60, and the highest that is kept. With their unit.
    std::string last;
    std::string average;
    std::string highest;
};

// What a value looks like, such as "1.25 ms" or "3 MB".
std::string statisticText(std::string_view name, beagle::Statistics::Kind kind, double value);

// The frame time, then everything else in a fixed order, and the phases of a frame last.
std::vector<StatisticRow> statisticRows(const beagle::Statistics& statistics);

}  // namespace mutt::shepherd
