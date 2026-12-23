#include "mutt/shepherd/statistic_rows.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <iterator>
#include <numeric>

namespace mutt::shepherd {
namespace {

struct Known {
    std::string_view name;
    std::string_view label;
    bool isPhase = false;
};

// Modules use their own names, which mean nothing to a user of the editor.
constexpr Known known[] = {
    {"greyhound/frame", "Frame time"},
    {"shepherd/frame", "Frame time"},
    {"greyhound/fixedSteps", "Fixed steps"},
    {"greyhound/droppedTime", "Dropped time"},
    {"dalmatian/drawCalls", "Draw calls"},
    {"dalmatian/sprites", "Sprites"},
    {"dalmatian/texturePages", "Texture pages"},
    {"corgi/objects", "Objects"},
    {"corgi/components", "Components"},
    {"boxer/activeBodies", "Active bodies"},
    {"boxer/step", "Physics simulation"},
    {"husky/memory", "Script memory"},
    {"corgi/phase/Input", "Input", true},
    {"corgi/phase/Start", "Start", true},
    {"corgi/phase/FixedUpdate", "Fixed update", true},
    {"corgi/phase/Physics", "Physics", true},
    {"corgi/phase/PhysicsEvents", "Physics events", true},
    {"corgi/phase/Update", "Update", true},
    {"corgi/phase/Animation", "Animation", true},
    {"corgi/phase/Camera", "Camera", true},
    {"corgi/phase/Structure", "Structure", true},
    {"corgi/phase/Render", "Render", true},
};

}  // namespace

std::string statisticText(std::string_view name, beagle::Statistics::Kind kind, double value) {
    if (kind == beagle::Statistics::Kind::Time) {
        return std::format("{:.2f} ms", value * 1000.0);
    }
    if (name.ends_with("emory")) {
        return value < 1024.0 * 1024.0 ? std::format("{:.0f} KB", value / 1024.0)
                                       : std::format("{:.1f} MB", value / (1024.0 * 1024.0));
    }
    return std::abs(value - std::round(value)) < 0.05 ? std::format("{:.0f}", value) : std::format("{:.1f}", value);
}

std::vector<StatisticRow> statisticRows(const beagle::Statistics& statistics) {
    std::vector<std::pair<std::size_t, StatisticRow>> rows;
    for (const auto& series : statistics.series()) {
        const auto* const place = std::ranges::find(known, std::string_view(series.name), &Known::name);
        StatisticRow row;
        row.name = series.name;
        // Modules of games can have numbers of their own.
        row.label = place != std::end(known) ? std::string(place->label)
                                             : series.name.substr(series.name.rfind('/') + 1);
        row.isPhase = place != std::end(known) && place->isPhase;
        if (const std::vector<double> values = statistics.history(series.name); !values.empty()) {
            const std::size_t recent = std::min<std::size_t>(values.size(), 60);
            const double sum = std::accumulate(values.end() - static_cast<std::ptrdiff_t>(recent), values.end(), 0.0);
            row.last = statisticText(series.name, series.kind, values.back());
            row.average = statisticText(series.name, series.kind, sum / static_cast<double>(recent));
            row.highest = statisticText(series.name, series.kind, *std::ranges::max_element(values));
        }
        rows.emplace_back(static_cast<std::size_t>(place - std::begin(known)), std::move(row));
    }
    // What is unknown comes after everything else but the phases.
    std::ranges::stable_sort(rows, {}, [](const auto& entry) {
        return std::pair(entry.second.isPhase, entry.first);
    });
    std::vector<StatisticRow> result;
    for (auto& entry : rows) {
        result.push_back(std::move(entry.second));
    }
    return result;
}

}  // namespace mutt::shepherd
