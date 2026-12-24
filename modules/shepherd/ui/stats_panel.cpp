#include <algorithm>
#include <format>
#include <utility>

#include "mutt/collie/registry.h"
#include "mutt/shepherd/project_files.h"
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

void StatsPanel::numbers(const Session& session, const Statistics& editor) {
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
}

// --- Captures ---

void StatsPanel::frameBars(const beagle::ProfileCapture& capture) {
    const ImVec2 low = ImGui::GetCursorScreenPos();
    const ImVec2 size{std::max(ImGui::GetContentRegionAvail().x, 1.0f), ImGui::GetTextLineHeight() * 3.0f};
    ImGui::InvisibleButton("Frames", size);
    const ImVec2 high{low.x + size.x, low.y + size.y};
    ImDrawList& list = *ImGui::GetWindowDrawList();
    list.AddRectFilled(low, high, ImGui::GetColorU32(ImGuiCol_FrameBg));
    double longest = 1e-6;
    for (const auto& frame : capture.frames) {
        longest = std::max(longest, frame.duration);
    }
    const auto count = static_cast<float>(capture.frames.size());
    const float width = std::min(size.x / count, ImGui::GetFontSize());
    const auto under = static_cast<std::size_t>(std::max(ImGui::GetMousePos().x - low.x, 0.0f) / width);
    const bool hovered = ImGui::IsItemHovered() && under < capture.frames.size();
    for (std::size_t i = 0; i < capture.frames.size(); ++i) {
        const double duration = capture.frames[i].duration;
        const float left = low.x + width * static_cast<float>(i);
        const float height = std::max(size.y * static_cast<float>(duration / longest), 1.0f);
        const ImU32 color = i == frame_                 ? Colors::selection
                            : duration > 1.0 / 60.0     ? ImGui::GetColorU32(Colors::error)
                            : hovered && i == under     ? ImGui::GetColorU32(ImGuiCol_PlotLinesHovered)
                                                        : ImGui::GetColorU32(ImGuiCol_PlotLines);
        list.AddRectFilled({left, high.y - height}, {left + std::max(width - 1.0f, 1.0f), high.y}, color);
    }
    const float limit = high.y - size.y * static_cast<float>(1.0 / 60.0 / longest);
    if (limit >= low.y) {
        list.AddLine({low.x, limit}, {high.x, limit}, ImGui::GetColorU32(ImGuiCol_Text));
    }
    if (hovered) {
        ImGui::SetTooltip("Frame %d: %.2f ms", static_cast<int>(under) + 1, capture.frames[under].duration * 1000.0);
    }
    if (ImGui::IsItemClicked() && hovered) {
        frame_ = under;
        outdated_ = true;
    }
}

namespace {

void nodes(const std::vector<beagle::ProfileNode>& list, bool open) {
    for (const beagle::ProfileNode& node : list) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        const bool shown = ImGui::TreeNodeEx(node.name.c_str(), ImGuiTreeNodeFlags_SpanAllColumns |
                                                                    (node.inside.empty() ? ImGuiTreeNodeFlags_Leaf : 0) |
                                                                    (open ? ImGuiTreeNodeFlags_DefaultOpen : 0));
        ImGui::TableNextColumn();
        ImGui::Text("%zu", node.calls);
        ImGui::TableNextColumn();
        ImGui::Text("%.3f ms", node.seconds * 1000.0);
        if (shown) {
            nodes(node.inside, false);
            ImGui::TreePop();
        }
    }
}

constexpr ImGuiTableFlags tableFlags = ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp;

}  // namespace

void StatsPanel::totals(const beagle::ProfileCapture& capture) {
    constexpr std::pair<const char*, beagle::ProfileKind> kinds[] = {{"Phases", beagle::ProfileKind::Phase},
                                                                     {"Systems", beagle::ProfileKind::System},
                                                                     {"Scripts", beagle::ProfileKind::Script},
                                                                     {"Other", beagle::ProfileKind::Other}};
    for (const auto& [label, kind] : kinds) {
        if (ImGui::RadioButton(label, kind_ == kind)) {
            kind_ = kind;
            totals_ = beagle::profileTotals(capture, kind_);
        }
        ImGui::SameLine();
    }
    ImGui::NewLine();
    if (!ImGui::BeginTable("Totals", 4, tableFlags)) {
        return;
    }
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_None, 3.0f);
    ImGui::TableSetupColumn("Calls", ImGuiTableColumnFlags_None, 1.0f);
    ImGui::TableSetupColumn("Per frame", ImGuiTableColumnFlags_None, 1.0f);
    ImGui::TableSetupColumn("Itself", ImGuiTableColumnFlags_None, 1.0f);
    ImGui::TableHeadersRow();
    const double perFrame = 1000.0 / static_cast<double>(capture.frames.size());
    for (const beagle::ProfileTotal& total : totals_) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(total.name.c_str());
        ImGui::TableNextColumn();
        ImGui::Text("%zu", total.calls);
        ImGui::TableNextColumn();
        ImGui::Text("%.3f ms", total.seconds * perFrame);
        ImGui::TableNextColumn();
        ImGui::Text("%.3f ms", total.ownSeconds * perFrame);
        ImGui::SetItemTooltip("Without what is measured inside it");
    }
    ImGui::EndTable();
}

void StatsPanel::profile(Session& session) {
    beagle::Profiler& profiler = session.profiler;
    const bool capturing = profiler.isCapturing();
    ImGui::BeginDisabled(capturing);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7.0f);
    if (ImGui::InputInt("frames", &frames_, 10, 100)) {
        frames_ = std::clamp(frames_, 1, 3600);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button(capturing ? "Stop###capture" : "Capture###capture")) {
        if (capturing) {
            profiler.finish();
        } else {
            profiler.start(frames_);
            frame_ = 0;
        }
        outdated_ = true;
    }
    if (capturing) {
        ImGui::SameLine();
        ImGui::TextDisabled(session.game() ? "Recording..." : "Recording begins with the game. Press F5.");
        return;
    }
    const beagle::ProfileCapture& capture = profiler.capture();
    if (capture.frames.empty()) {
        ImGui::TextDisabled("A capture shows what the frames of the game spend their time on.");
        return;
    }
    ImGui::SameLine();
    if (ImGui::Button("Save")) {
        const auto saved = saveCapture(session.platform().files(), session.engine().project().folder, capture);
        if (saved) {
            session.notices().inform("The capture is in " + *saved);
        } else {
            session.notices().warn(saved.error().text());
        }
    }
    ImGui::SetItemTooltip("Writes a file for chrome://tracing, Perfetto, and similar tools");
    frameBars(capture);
    if (std::exchange(outdated_, false)) {
        frame_ = std::min(frame_, capture.frames.size() - 1);
        tree_ = beagle::profileTree(capture, frame_);
        totals_ = beagle::profileTotals(capture, kind_);
    }
    const float width = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    const float height = std::max(ImGui::GetContentRegionAvail().y, ImGui::GetFontSize() * 6.0f);
    if (ImGui::BeginChild("Frame", {width, height})) {
        ImGui::Text("Frame %d: %.2f ms", static_cast<int>(frame_) + 1, capture.frames[frame_].duration * 1000.0);
        if (ImGui::BeginTable("Scopes", 3, tableFlags)) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_None, 3.0f);
            ImGui::TableSetupColumn("Calls", ImGuiTableColumnFlags_None, 1.0f);
            ImGui::TableSetupColumn("Time", ImGuiTableColumnFlags_None, 1.0f);
            ImGui::TableHeadersRow();
            nodes(tree_, true);
            ImGui::EndTable();
        }
    }
    ImGui::EndChild();
    ImGui::SameLine();
    if (ImGui::BeginChild("All frames", {width, height})) {
        totals(capture);
    }
    ImGui::EndChild();
}

// --- Resources ---

void StatsPanel::resources(Session& session) {
    // Also when the page is opened.
    const bool opened = std::exchange(reportShown_, ImGui::GetFrameCount()) != ImGui::GetFrameCount() - 1;
    if (ImGui::Button("Refresh") || opened || !report_) {
        std::vector<corgi::ReportedWorld> worlds{{&session.document().world(), session.game() ? "Scene" : ""}};
        if (session.game()) {
            worlds.push_back({&session.game()->world(), "Game"});
        }
        report_ = corgi::resourceReport(session.engine().assets(), worlds);
    }
    ImGui::SameLine();
    const auto bytes = [](std::size_t size) {
        return statisticText("memory", Statistics::Kind::Level, static_cast<double>(size));
    };
    ImGui::Text("Assets: %zu, with %s in memory and %s on the GPU", report_->assets.size(), bytes(report_->total.main).c_str(),
                bytes(report_->total.gpu).c_str());
    for (const labrador::AssetFailure& failure : report_->failures) {
        ImGui::PushStyleColor(ImGuiCol_Text, Colors::error);
        ImGui::TextWrapped("%s: %s%s", failure.path.c_str(), failure.reason.c_str(),
                           failure.requester.empty() ? "" : (" (needed by " + failure.requester + ")").c_str());
        ImGui::PopStyleColor();
    }
    if (!ImGui::BeginTable("Assets", 6, tableFlags, {0.0f, std::max(ImGui::GetContentRegionAvail().y, ImGui::GetFontSize() * 6.0f)})) {
        return;
    }
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Asset", ImGuiTableColumnFlags_None, 3.0f);
    ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_None, 1.0f);
    ImGui::TableSetupColumn("Memory", ImGuiTableColumnFlags_None, 1.0f);
    ImGui::TableSetupColumn("GPU", ImGuiTableColumnFlags_None, 1.0f);
    ImGui::TableSetupColumn("References", ImGuiTableColumnFlags_None, 1.0f);
    ImGui::TableSetupColumn("Held by", ImGuiTableColumnFlags_None, 3.0f);
    ImGui::TableHeadersRow();
    for (const corgi::ResourceReport::Asset& asset : report_->assets) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        if (ImGui::Selectable(asset.path.c_str(), false, ImGuiSelectableFlags_SpanAllColumns) &&
            session.engine().assets().index().find(asset.path)) {
            session.selectAssets({asset.path});
            session.revealing = asset.path;
        }
        std::string all;
        for (const std::string& holder : asset.holders) {
            all += (all.empty() ? "" : "\n") + holder;
        }
        ImGui::SetItemTooltip("%s", all.empty() ? "Held by the engine or by scripts" : all.c_str());
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(collie::labelFor(asset.type).c_str());
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(asset.memory.main ? bytes(asset.memory.main).c_str() : "-");
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(asset.memory.gpu ? bytes(asset.memory.gpu).c_str() : "-");
        ImGui::TableNextColumn();
        ImGui::Text("%zu", asset.references);
        ImGui::TableNextColumn();
        if (asset.holders.empty()) {
            ImGui::TextDisabled("The engine or scripts");
        } else {
            const std::size_t more = asset.holders.size() - 1;
            ImGui::TextUnformatted((asset.holders.front() + (more ? std::format(" and {} more", more) : "")).c_str());
        }
    }
    ImGui::EndTable();
}

void StatsPanel::draw(Session& session, const Statistics& editor) {
    if (ImGui::Begin("Stats") && ImGui::BeginTabBar("Pages")) {
        const auto page = [](const char* name, bool measures, const auto& content) {
            if (!ImGui::BeginTabItem(name)) {
                return;
            }
            if (measures && !MUTT_DEV) {
                ImGui::TextWrapped("This is a release build, which measures nothing.");
            } else {
                content();
            }
            ImGui::EndTabItem();
        };
        page("Numbers", true, [&] { numbers(session, editor); });
        page("Capture", true, [&] { profile(session); });
        page("Resources", false, [&] { resources(session); });
        ImGui::EndTabBar();
    }
    ImGui::End();
}

}  // namespace mutt::shepherd::ui
