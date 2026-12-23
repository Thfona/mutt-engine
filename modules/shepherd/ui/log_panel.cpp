#include <format>

#include "mutt/engine/engine.h"
#include "panels.h"

namespace mutt::shepherd::ui {
namespace {

using beagle::Severity;

ImVec4 colorOf(Severity severity) {
    switch (severity) {
        case Severity::Error: return Colors::error;
        case Severity::Warning: return Colors::warning;
        case Severity::Debug: return ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
        case Severity::Info: break;
    }
    return ImGui::GetStyleColorVec4(ImGuiCol_Text);
}

}  // namespace

void LogPanel::draw(Session& session, LogHistory& log) {
    if (!ImGui::Begin("Log")) {
        ImGui::End();
        return;
    }
    const LogHistory::Counts counts = log.counts();
    bool changed = false;
    if (ImGui::Button("Clear")) {
        log.clear();
    }
    ImGui::SameLine();
    changed |= ImGui::Checkbox(std::format("Info {}###info", counts.info).c_str(), &filter_.info);
    ImGui::SameLine();
    changed |= ImGui::Checkbox(std::format("Warnings {}###warnings", counts.warnings).c_str(), &filter_.warnings);
    ImGui::SameLine();
    changed |= ImGui::Checkbox(std::format("Errors {}###errors", counts.errors).c_str(), &filter_.errors);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.0f);
    if (beginCombo("##category", filter_.category.empty() ? "All categories" : filter_.category.c_str())) {
        if (ImGui::Selectable("All categories", filter_.category.empty())) {
            filter_.category.clear();
            changed = true;
        }
        for (const std::string& category : log.categories()) {
            if (ImGui::Selectable(category.c_str(), category == filter_.category)) {
                filter_.category = category;
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1.0f);
    changed |= ImGui::InputTextWithHint("##search", "Search", &filter_.text);

    if (const std::uint64_t version = log.version(); changed || version != version_) {
        version_ = version;
        entries_ = log.entries(filter_);
    }
    ImGui::BeginChild("Messages", {0, 0}, ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
    // New messages stay in view unless the user has scrolled up to read older ones.
    const bool atEnd = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1.0f;
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(entries_.size()));
    while (clipper.Step()) {
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
            const LogEntry& entry = entries_[static_cast<std::size_t>(i)];
            std::string line = beagle::formatMessage(entry.message);
            // Every row has the same height. The rest of a long message is in its tooltip.
            line = line.substr(0, line.find('\n'));
            if (entry.count > 1) {
                line = std::format("({}x) {}", entry.count, line);
            }
            ImGui::PushStyleColor(ImGuiCol_Text, colorOf(entry.message.severity));
            const bool clicked = ImGui::Selectable(std::format("{}###{}", line, entry.number).c_str(),
                                                   entry.number == selected_);
            ImGui::PopStyleColor();
            if (clicked) {
                selected_ = entry.number;
                const auto place = assetNamedIn(session.engine().assets().index(), entry.message.text);
                if (const Id64 object = objectNamedIn(session.objects(), entry.message.text)) {
                    session.selection.set({object});
                } else if (place) {
                    session.revealing = place->path;
                }
                if (place && place->line > 0) {
                    session.opening = Session::OpenRequest{place->path, place->line};
                }
            }
            if (ImGui::BeginPopupContextItem()) {
                if (ImGui::MenuItem("Copy")) {
                    session.notices().check(session.platform().setClipboardText(entry.message.text));
                }
                ImGui::EndPopup();
            }
            ImGui::SetItemTooltip("%s", entry.message.text.c_str());
        }
    }
    if (atEnd) {
        ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();
    ImGui::End();
}

}  // namespace mutt::shepherd::ui
