#include <algorithm>
#include <format>
#include <utility>

#include "mutt/engine/engine.h"
#include "mutt/shepherd/asset_commands.h"
#include "mutt/shepherd/project_settings.h"
#include "panels.h"

namespace mutt::shepherd::ui {
namespace {

constexpr ImU32 missingColor = IM_COL32(255, 190, 65, 70);

bool isFound(const std::string& key, const std::vector<const std::string*>& texts, const std::string& search) {
    return matchesSearch(key, search) ||
           std::ranges::any_of(texts, [&](const std::string* text) { return text && matchesSearch(*text, search); });
}

}  // namespace

void StringsWindow::show(std::string file) {
    file_ = std::move(file);
    open = true;
    ImGui::SetWindowFocus("Strings");
}

void StringsWindow::load(Session& session) {
    std::vector<Column> columns;
    const collie::Value section = session.engine().project().section("localization");
    if (const collie::Object* data = section.asObject()) {
        for (const Language& language : languagesOf(*data)) {
            columns.push_back({language.name, currentPath(session.document(), language.file), {}});
        }
    }
    // A file of no language is shown alone.
    const bool isOther = !file_.empty() && std::ranges::find(columns, file_, &Column::path) == columns.end();
    if (isOther) {
        columns = {{nameOf(file_), file_, {}}};
    }
    for (Column& column : columns) {
        // Loading keeps it current.
        column.table = session.engine().assets().load<papillon::StringTable>(column.path, "the editor");
    }
    hasLanguages_ = !isOther;
    columns_ = std::move(columns);
}

float StringsWindow::rowHeight(const std::string& key, const std::vector<const std::string*>& texts) const {
    const ImGuiStyle& style = ImGui::GetStyle();
    float height = ImGui::CalcTextSize(key.c_str()).y;
    for (std::size_t i = 0; i < texts.size(); ++i) {
        const float width = std::max(widths_[i] - style.FramePadding.x * 2.0f, ImGui::GetFontSize());
        if (texts[i]) {
            // The space at the end is the line after a line break.
            height = std::max(height, ImGui::CalcTextSize((*texts[i] + " ").c_str(), nullptr, false, width).y);
        }
    }
    return height + style.FramePadding.y * 2.0f;
}

void StringsWindow::row(Session& session, const std::string& key, const std::vector<const std::string*>& texts,
                        float height) {
    std::vector<std::string> files;
    for (const Column& column : columns_) {
        files.push_back(column.path);
    }
    const float button = ImGui::GetFrameHeight();
    ImGui::SetNextItemWidth(-(button + ImGui::GetStyle().ItemInnerSpacing.x));
    if (std::string changed; finishedText(std::format("##key {}", key).c_str(), key, changed)) {
        session.later([&session, files, key, changed] {
            session.notices().check(renameText(session.document(), files, key, changed));
        });
    }
    ImGui::SetItemTooltip("Scenes and scripts that use this key have to be changed as well");
    ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
    if (ImGui::Button(std::format("x##{}", key).c_str(), {button, 0})) {
        session.later([&session, files, key] {
            session.notices().check(removeText(session.document(), files, key));
        });
    }
    ImGui::SetItemTooltip("Remove from all languages");
    for (std::size_t i = 0; i < columns_.size(); ++i) {
        ImGui::TableNextColumn();
        widths_[i] = ImGui::GetContentRegionAvail().x;
        if (!columns_[i].table) {
            continue;
        }
        const bool isMissing = !texts[i] || texts[i]->empty();
        if (isMissing) {
            ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, missingColor);
        }
        const std::string before = texts[i] ? *texts[i] : std::string();
        std::string shown = before;
        ImGui::InputTextMultiline(std::format("##{} {}", columns_[i].name, key).c_str(), &shown, {-FLT_MIN, height},
                                  ImGuiInputTextFlags_CtrlEnterForNewLine | ImGuiInputTextFlags_WordWrap |
                                      ImGuiInputTextFlags_NoHorizontalScroll);
        if (ImGui::IsItemActive()) {
            editing_ = key;
        }
        if (ImGui::IsItemDeactivatedAfterEdit() && shown != before) {
            session.later([&session, files, file = columns_[i].path, key, shown] {
                session.notices().check(changeText(session.document(), files, file, key, shown));
            });
        }
        if (isMissing) {
            ImGui::SetItemTooltip("Missing. The game shows the text of the default language");
        }
    }
}

void StringsWindow::table(Session& session) {
    std::map<std::string, std::vector<const std::string*>, std::less<>> keys;
    for (std::size_t i = 0; i < columns_.size(); ++i) {
        if (columns_[i].table) {
            for (const auto& [key, text] : columns_[i].table->strings()) {
                keys.try_emplace(key, columns_.size()).first->second[i] = &text;
            }
        }
    }
    const auto isMissing = [&](const std::vector<const std::string*>& texts, std::size_t i) {
        return columns_[i].table && (!texts[i] || texts[i]->empty());
    };
    const float unit = ImGui::GetFontSize();
    ImGui::SetNextItemWidth(unit * 14.0f);
    ImGui::InputTextWithHint("##search", "Search", &search_);
    ImGui::SameLine();
    ImGui::Checkbox("Only missing", &onlyMissing_);
    ImGui::SameLine(0.0f, unit * 2.0f);
    ImGui::SetNextItemWidth(unit * 14.0f);
    const bool entered = ImGui::InputTextWithHint("##new key", "menu.start", &newKey_, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    ImGui::BeginDisabled(newKey_.empty());
    if ((ImGui::Button("Add key") || entered) && !newKey_.empty()) {
        std::vector<std::string> files;
        for (const Column& column : columns_) {
            files.push_back(column.path);
        }
        session.later([this, &session, files] {
            if (session.notices().check(addText(session.document(), files, newKey_))) {
                // The new one must not be hidden.
                search_.clear();
                scrollTo_ = std::exchange(newKey_, {});
            }
        });
    }
    ImGui::EndDisabled();

    widths_.resize(columns_.size(), unit * 14.0f);
    const int count = static_cast<int>(columns_.size()) + 1;
    if (!ImGui::BeginTable("Texts", count,
                           ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY |
                               ImGuiTableFlags_ScrollX | ImGuiTableFlags_SizingFixedFit)) {
        return;
    }
    ImGui::TableSetupScrollFreeze(1, 1);
    ImGui::TableSetupColumn("Key", ImGuiTableColumnFlags_WidthFixed, unit * 14.0f);
    for (std::size_t i = 0; i < columns_.size(); ++i) {
        const auto missing =
            std::ranges::count_if(keys, [&](const auto& entry) { return isMissing(entry.second, i); });
        const std::string title = !columns_[i].table ? columns_[i].name + " (not loaded)"
                                  : missing > 0      ? std::format("{} ({} missing)", columns_[i].name, missing)
                                                     : columns_[i].name;
        ImGui::TableSetupColumn(std::format("{}###{}", title, columns_[i].name).c_str(), ImGuiTableColumnFlags_WidthFixed,
                                unit * 22.0f);
    }
    ImGui::TableHeadersRow();
    const std::string editing = std::exchange(editing_, {});
    for (const auto& [key, texts] : keys) {
        bool isShown = isFound(key, texts, search_);
        if (isShown && onlyMissing_) {
            isShown = false;
            for (std::size_t i = 0; i < columns_.size(); ++i) {
                isShown = isShown || isMissing(texts, i);
            }
        }
        // What is being written stays, whatever it is.
        if (!isShown && key != editing) {
            continue;
        }
        const float height = rowHeight(key, texts);
        ImGui::TableNextRow(ImGuiTableRowFlags_None, height + ImGui::GetStyle().CellPadding.y * 2.0f);
        const bool isTarget = key == scrollTo_;
        if (isTarget) {
            ImGui::SetScrollHereY();
            scrollTo_.clear();
        }
        // The rest of a long table only takes its space.
        ImGui::TableNextColumn();
        const float top = ImGui::GetCursorScreenPos().y;
        const ImRect& visible = ImGui::GetCurrentWindow()->InnerClipRect;
        if (isTarget || key == editing || (top < visible.Max.y && top + height > visible.Min.y)) {
            row(session, key, texts, height);
        }
    }
    ImGui::EndTable();
}

void StringsWindow::draw(Session& session) {
    if (!open) {
        columns_.clear();
        return;
    }
    const float unit = ImGui::GetFontSize();
    ImGui::SetNextWindowSize({unit * 62.0f, unit * 32.0f}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, {0.5f, 0.5f});
    if (ImGui::Begin("Strings", &open)) {
        load(session);
        if (columns_.empty()) {
            ImGui::TextWrapped("The game has no languages yet. Create a string table with + in the Assets panel, and add "
                               "it under Edit > Project settings > Languages.");
        } else {
            if (!hasLanguages_) {
                ImGui::TextWrapped("This file belongs to no language of the game. Add it under Edit > Project settings > "
                                   "Languages.");
            }
            table(session);
        }
    }
    ImGui::End();
}

}  // namespace mutt::shepherd::ui
