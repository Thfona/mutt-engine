#include <algorithm>
#include <format>
#include <utility>

#include "mutt/shepherd/statistic_rows.h"
#include "panels.h"

namespace mutt::shepherd::ui {
namespace {

using beagle::Statistics;

// The next of 1, 2, 5, 10, 20, and so on, so that the scale does not change all the time.
double roundUp(double value) {
    double step = 1.0;
    while (step * 10.0 < value) {
        step *= 10.0;
    }
    while (step > value && step > 1e-6) {
        step /= 10.0;
    }
    for (const double factor : {1.0, 2.0, 5.0}) {
        if (step * factor >= value) {
            return step * factor;
        }
    }
    return step * 10.0;
}

// Nothing but its frame if there are no statistics.
void graph(const Statistics* statistics, const std::string& name) {
    const ImVec2 low = ImGui::GetCursorScreenPos();
    const ImVec2 available = ImGui::GetContentRegionAvail();
    const ImVec2 size{std::max(available.x, 1.0f), std::max(available.y, 1.0f)};
    ImGui::InvisibleButton("Graph", size);
    const ImVec2 high{low.x + size.x, low.y + size.y};
    ImDrawList& list = *ImGui::GetWindowDrawList();
    list.AddRectFilled(low, high, ImGui::GetColorU32(ImGuiCol_FrameBg));
    const std::vector<StatisticRow> rows = statistics ? statisticRows(*statistics) : std::vector<StatisticRow>();
    const auto row = std::ranges::find(rows, name, &StatisticRow::name);
    if (row == rows.end()) {
        return;
    }
    const auto kind = std::ranges::find(statistics->series(), name, &Statistics::Series::name)->kind;
    const std::vector<double> values = statistics->history(name);
    if (values.empty()) {
        return;
    }
    // A frame has 16.7 ms at 60 frames per second, so shorter ones are shown on the same scale.
    const double least = kind == Statistics::Kind::Time ? 0.02 : 1.0;
    const double top = std::max(roundUp(*std::ranges::max_element(values)), least);
    const auto xOf = [&](std::size_t i) {
        // The newest frame is always at the right.
        const std::size_t place = Statistics::keptFrames - values.size() + i;
        return low.x + size.x * static_cast<float>(place) / static_cast<float>(Statistics::keptFrames - 1);
    };
    // The names are above the highest value.
    const float height = std::max(size.y - ImGui::GetTextLineHeight() - 2.0f, 1.0f);
    const auto yOf = [&](double value) { return high.y - 1.0f - (height - 1.0f) * static_cast<float>(value / top); };
    const ImU32 line = ImGui::GetColorU32(ImGuiCol_Border);
    const ImU32 faint = ImGui::GetColorU32(ImGuiCol_TextDisabled);
    if (kind == Statistics::Kind::Time && top <= 0.1) {
        const float y = yOf(1.0 / 60.0);
        list.AddLine({low.x, y}, {high.x, y}, line);
        list.AddText({low.x + 4.0f, y}, faint, "60 per second");
    }
    list.PushClipRect(low, high, true);
    for (std::size_t i = 0; i < values.size(); ++i) {
        list.PathLineTo({xOf(i), yOf(values[i])});
    }
    list.PathStroke(ImGui::GetColorU32(ImGuiCol_PlotLines), 1.5f);
    list.PopClipRect();
    list.AddText({low.x + 4.0f, low.y}, faint, statisticText(name, kind, top).c_str());
    const ImVec2 title = ImGui::CalcTextSize(row->label.c_str());
    list.AddText({high.x - title.x - 4.0f, low.y}, ImGui::GetColorU32(ImGuiCol_Text), row->label.c_str());
    if (ImGui::IsItemHovered()) {
        const float along = std::clamp((ImGui::GetMousePos().x - low.x) / size.x, 0.0f, 1.0f);
        const auto place = static_cast<std::size_t>(along * static_cast<float>(Statistics::keptFrames - 1) + 0.5f);
        const std::size_t missing = Statistics::keptFrames - values.size();
        if (place >= missing) {
            const std::size_t i = place - missing;
            list.AddLine({xOf(i), low.y}, {xOf(i), high.y}, line);
            const std::size_t age = values.size() - 1 - i;
            ImGui::SetTooltip("%s: %s\n%s", row->label.c_str(), statisticText(name, kind, values[i]).c_str(),
                              age == 0   ? "The last frame"
                              : age == 1 ? "1 frame ago"
                                         : std::format("{} frames ago", age).c_str());
        }
    }
}

}  // namespace

void StatsPanel::rows(const Statistics& statistics, bool ofEditor) {
    if (!ImGui::BeginTable(ofEditor ? "Editor" : "Game", 4,
                           ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        return;
    }
    ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_None, 2.0f);
    ImGui::TableSetupColumn("Last frame", ImGuiTableColumnFlags_None, 1.0f);
    ImGui::TableSetupColumn("Average", ImGuiTableColumnFlags_None, 1.0f);
    ImGui::TableSetupColumn("Highest", ImGuiTableColumnFlags_None, 1.0f);
    ImGui::TableHeadersRow();
    bool inPhases = false;
    for (const StatisticRow& row : statisticRows(statistics)) {
        if (row.isPhase && !std::exchange(inPhases, true)) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextDisabled("Time per phase");
        }
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        if (ImGui::Selectable(std::format("{}##{}", row.label, row.name).c_str(),
                              ofEditor == ofEditor_ && row.name == chosen_, ImGuiSelectableFlags_SpanAllColumns)) {
            ofEditor_ = ofEditor;
            chosen_ = row.name;
        }
        for (const std::string* text : {&row.last, &row.average, &row.highest}) {
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(text->c_str());
        }
    }
    ImGui::EndTable();
}

void StatsPanel::draw(const Session& session, const Statistics& editor) {
    if (!ImGui::Begin("Stats")) {
        ImGui::End();
        return;
    }
    if (!MUTT_DEV) {
        ImGui::TextWrapped("This is a release build, which collects no statistics.");
        ImGui::End();
        return;
    }
    const PlaySession* game = session.game();
    const Statistics* const shown = ofEditor_ ? &editor : game ? &game->statistics() : nullptr;
    // The graph is beside the list if the panel is wide, and otherwise above it.
    const ImVec2 area = ImGui::GetContentRegionAvail();
    const float line = ImGui::GetTextLineHeight();
    const bool wide = area.x > 45.0f * line;
    const ImVec2 graphSize = wide ? ImVec2{area.x * 0.5f, area.y} : ImVec2{area.x, line * 7.0f};
    const auto drawGraph = [&] {
        if (ImGui::BeginChild("Graph area", graphSize)) {
            graph(shown, chosen_);
        }
        ImGui::EndChild();
    };
    if (!wide) {
        drawGraph();
    }
    if (ImGui::BeginChild("List", {wide ? area.x - graphSize.x - ImGui::GetStyle().ItemSpacing.x : 0.0f, 0.0f})) {
        if (game) {
            boldText("Game");
            rows(game->statistics(), false);
        } else {
            ImGui::TextDisabled("Press F5 to see the numbers of the game.");
        }
        const bool open = ImGui::CollapsingHeader("Editor");
        ImGui::SetItemTooltip("The work of the editor itself, which the numbers of the game do not include");
        if (open) {
            rows(editor, true);
        }
    }
    ImGui::EndChild();
    if (wide) {
        ImGui::SameLine();
        drawGraph();
    }
    ImGui::End();
}

}  // namespace mutt::shepherd::ui
