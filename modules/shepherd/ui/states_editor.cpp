#include <algorithm>
#include <format>
#include <span>
#include <utility>

#include "mutt/shepherd/asset_commands.h"
#include "panels.h"

namespace mutt::shepherd::ui {
namespace {

using States = poodle::AnimationStates;
using Kind = States::Parameter::Kind;
using Test = States::Condition::Test;

constexpr const char* kinds[] = {"number", "true or false", "trigger"};  // in the order of Kind
constexpr const char* tests[] = {"==", "!=", "<", "<=", ">", ">="};      // in the order of Test

template <class List>
std::string freeName(const List& list, const std::string& stem) {
    for (int number = 1;; ++number) {
        std::string name = number == 1 ? stem : std::format("{} {}", stem, number);
        if (std::ranges::find(list, name, [](const auto& item) { return item.name; }) == list.end()) {
            return name;
        }
    }
}

bool removeButton(const char* tooltip) {
    ImGui::SameLine();
    const bool pressed = ImGui::Button("x", {ImGui::GetFrameHeight(), 0});
    ImGui::SetItemTooltip("%s", tooltip);
    return pressed;
}

// Chooses one of a list by its number. Returns whether it changed.
template <class List, class Name>
bool choose(const char* id, const List& list, std::size_t& chosen, Name name, float width) {
    bool changed = false;
    ImGui::SetNextItemWidth(width);
    if (beginCombo(id, chosen < std::size(list) ? name(list[chosen]) : "")) {
        for (std::size_t i = 0; i < std::size(list); ++i) {
            if (ImGui::Selectable(name(list[i]), i == chosen) && i != chosen) {
                chosen = i;
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}

const char* nameOfItem(const States::Parameter& parameter) { return parameter.name.c_str(); }
const char* nameOfItem(const States::State& state) { return state.name.c_str(); }

}  // namespace

void StatesEditor::parameters(Session& session, StatesData& data) {
    const float unit = ImGui::GetFontSize();
    for (std::size_t i = 0; i < data.parameters.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        States::Parameter& parameter = data.parameters[i];
        ImGui::SetNextItemWidth(unit * 6.0f);
        if (finishedText("##parameter", parameter.name, parameter.name)) {
            change_ = "Rename Parameter";
        }
        ImGui::SameLine();
        auto kind = static_cast<std::size_t>(parameter.kind);
        if (choose("##kind", kinds, kind, [](const char* name) { return name; }, unit * 6.0f)) {
            setParameterKind(data, i, static_cast<Kind>(kind));
            change_ = "Change Parameter";
        }
        if (parameter.kind == Kind::Bool) {
            ImGui::SameLine();
            if (bool on = parameter.value != 0.0; ImGui::Checkbox("##start value", &on)) {
                parameter.value = on ? 1.0 : 0.0;
                change_ = "Change Parameter";
            }
            ImGui::SetItemTooltip("At the start");
        } else if (parameter.kind == Kind::Number) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(unit * 3.5f);
            if (finishedNumber("##start value", parameter.value)) {
                change_ = "Change Parameter";
            }
            ImGui::SetItemTooltip("At the start");
        }
        const bool removed = removeButton("Remove");
        ImGui::PopID();
        if (removed) {
            change_ = session.notices().check(removeParameter(data, i)) ? "Remove Parameter" : change_;
            return;
        }
    }
    if (ImGui::Button("Add parameter")) {
        data.parameters.push_back({freeName(data.parameters, "parameter"), Kind::Number, 0.0});
        change_ = "Add Parameter";
    }
}

void StatesEditor::states(Session& session, StatesData& data) {
    const float unit = ImGui::GetFontSize();
    for (std::size_t i = 0; i < data.states.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        States::State& state = data.states[i];
        if (ImGui::RadioButton("##start", data.start == i) && data.start != i) {
            data.start = i;
            change_ = "Change First State";
        }
        ImGui::SetItemTooltip("The first state");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(unit * 6.0f);
        if (finishedText("##state", state.name, state.name)) {
            change_ = "Rename State";
        }
        ImGui::SameLine();
        const labrador::AssetEntry* clip =
            state.clipReference.id ? session.engine().assets().index().find(state.clipReference.id) : nullptr;
        const std::string shown = clip ? clip->path : state.clipReference.path;
        ImGui::SetNextItemWidth(unit * 8.0f);
        if (beginCombo("##clip", shown.empty() ? "Choose a clip" : nameOf(shown).c_str(), ImGuiComboFlags_HeightLarge)) {
            searchBox(search_);
            for (const labrador::AssetEntry* entry : session.engine().assets().entriesOfType(poodle::Clip::assetTypeName)) {
                if (matchesSearch(entry->path, search_) && ImGui::Selectable(entry->path.c_str(), entry->path == shown)) {
                    state.clipReference = {entry->id, entry->path};
                    change_ = "Change Clip";
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("%s", shown.c_str());
        ImGui::SameLine();
        ImGui::SetNextItemWidth(unit * 6.5f);
        if (beginCombo("##speed", state.speedFrom ? data.parameters[*state.speedFrom].name.c_str() : "Normal speed")) {
            if (ImGui::Selectable("Normal speed", !state.speedFrom)) {
                state.speedFrom.reset();
                change_ = "Change Speed";
            }
            for (std::size_t parameter = 0; parameter < data.parameters.size(); ++parameter) {
                if (data.parameters[parameter].kind == Kind::Number &&
                    ImGui::Selectable(data.parameters[parameter].name.c_str(), state.speedFrom == parameter)) {
                    state.speedFrom = parameter;
                    change_ = "Change Speed";
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("A parameter that the speed of the clip is multiplied by");
        const bool removed = removeButton("Remove, together with its transitions");
        ImGui::PopID();
        if (removed) {
            change_ = session.notices().check(removeState(data, i)) ? "Remove State" : change_;
            return;
        }
    }
    if (ImGui::Button("Add state")) {
        data.states.push_back({freeName(data.states, "state"), data.states.back().clipReference, std::nullopt, {}});
        change_ = "Add State";
    }
}

bool StatesEditor::condition(const StatesData& data, States::Condition& condition) {
    const float unit = ImGui::GetFontSize();
    bool changed = false;
    if (choose("##parameter", data.parameters, condition.parameter, [](const auto& item) { return nameOfItem(item); },
               unit * 6.0f)) {
        condition.test = Test::Equal;
        condition.value = data.parameters[condition.parameter].kind == Kind::Number ? 0.0 : 1.0;
        changed = true;
    }
    const Kind kind = data.parameters[condition.parameter].kind;
    if (kind == Kind::Trigger) {
        return changed;
    }
    ImGui::SameLine();
    auto test = static_cast<std::size_t>(condition.test);
    const std::span shown(tests, kind == Kind::Bool ? 2 : std::size(tests));
    if (choose("##test", shown, test, [](const char* name) { return name; }, unit * 3.5f)) {
        condition.test = static_cast<Test>(test);
        changed = true;
    }
    ImGui::SameLine();
    if (kind == Kind::Bool) {
        if (bool on = condition.value != 0.0; ImGui::Checkbox("##value", &on)) {
            condition.value = on ? 1.0 : 0.0;
            changed = true;
        }
    } else {
        ImGui::SetNextItemWidth(unit * 3.5f);
        changed = finishedNumber("##value", condition.value) || changed;
    }
    return changed;
}

void StatesEditor::transitions(StatesData& data) {
    const float unit = ImGui::GetFontSize();
    for (std::size_t i = 0; i < data.transitions.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        States::Transition& transition = data.transitions[i];
        ImGui::Button("=", {ImGui::GetFrameHeight(), 0});
        ImGui::SetItemTooltip("Drag to change the order. The first transition that applies is taken");
        if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceNoPreviewTooltip)) {
            ImGui::SetDragDropPayload("TRANSITION", &i, sizeof(i));
            ImGui::EndDragDropSource();
        }
        bool moved = false;
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("TRANSITION")) {
                const std::size_t from = *static_cast<const std::size_t*>(payload->Data);
                if (from < data.transitions.size() && from != i) {
                    States::Transition taken = std::move(data.transitions[from]);
                    data.transitions.erase(data.transitions.begin() + static_cast<std::ptrdiff_t>(from));
                    data.transitions.insert(data.transitions.begin() + static_cast<std::ptrdiff_t>(i), std::move(taken));
                    change_ = "Move Transition";
                    moved = true;
                }
            }
            ImGui::EndDragDropTarget();
        }
        if (moved) {
            ImGui::PopID();
            return;
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(unit * 6.0f);
        if (beginCombo("##from", transition.from ? data.states[*transition.from].name.c_str() : "Any state")) {
            if (ImGui::Selectable("Any state", !transition.from)) {
                transition.from.reset();
                change_ = "Change Transition";
            }
            for (std::size_t state = 0; state < data.states.size(); ++state) {
                if (ImGui::Selectable(data.states[state].name.c_str(), transition.from == state)) {
                    transition.from = state;
                    change_ = "Change Transition";
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::TextUnformatted("to");
        ImGui::SameLine();
        if (choose("##to", data.states, transition.to, [](const auto& item) { return nameOfItem(item); }, unit * 6.0f)) {
            change_ = "Change Transition";
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(transition.when.empty());  // it needs something to wait for
        if (ImGui::Checkbox("At the end", &transition.atEnd)) {
            change_ = "Change Transition";
        }
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("Waits until the clip has finished. A clip that loops never does");
        bool removed = removeButton("Remove");
        ImGui::Indent(unit * 2.0f);
        for (std::size_t j = 0; j < transition.when.size(); ++j) {
            ImGui::PushID(static_cast<int>(j));
            ImGui::TextUnformatted(j == 0 ? "if" : "and");
            ImGui::SameLine(unit * 4.8f);
            if (condition(data, transition.when[j])) {
                change_ = "Change Condition";
            }
            ImGui::BeginDisabled(transition.when.size() == 1 && !transition.atEnd);
            const bool gone = removeButton("Remove. A transition needs a condition or \"At the end\"");
            ImGui::EndDisabled();
            ImGui::PopID();
            if (gone) {
                transition.when.erase(transition.when.begin() + static_cast<std::ptrdiff_t>(j));
                change_ = "Remove Condition";
                break;
            }
        }
        ImGui::BeginDisabled(data.parameters.empty());
        if (ImGui::Button("Add condition")) {
            const bool isNumber = data.parameters.front().kind == Kind::Number;
            transition.when.push_back({.parameter = 0, .test = Test::Equal, .value = isNumber ? 0.0 : 1.0});
            change_ = "Add Condition";
        }
        ImGui::EndDisabled();
        ImGui::Unindent(unit * 2.0f);
        ImGui::PopID();
        if (removed) {
            data.transitions.erase(data.transitions.begin() + static_cast<std::ptrdiff_t>(i));
            change_ = "Remove Transition";
            return;
        }
    }
    if (ImGui::Button("Add transition")) {
        data.transitions.push_back({.from = 0, .to = data.states.size() - 1, .when = {}, .atEnd = true});
        change_ = "Add Transition";
    }
}

void StatesEditor::draw(Session& session, const std::string& path) {
    // Loading keeps it current, and says when the file has changed.
    loaded_ = session.engine().assets().load<States>(path, "the editor");
    if (loaded_ && (path != path_ || version_ != loaded_.version())) {
        auto data = readStates(session.document(), path);
        if (!data) {
            loaded_ = {};
        } else {
            data_ = std::move(data).value();
            path_ = path;
            version_ = loaded_.version();
        }
    }
    if (!loaded_) {
        path_.clear();
        ImGui::TextWrapped("These animation states could not be loaded.");
        return;
    }
    // The controls change a copy, which is written if they say so.
    StatesData data = data_;
    change_ = nullptr;
    const float unit = ImGui::GetFontSize();
    ImGui::BeginChild("Parameters", {unit * 20.0f, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);
    boldText("Parameters");
    parameters(session, data);
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("States", {unit * 28.0f, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);
    boldText("States");
    states(session, data);
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("Transitions", {0, 0}, ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
    boldText("Transitions, of which the first that applies is taken");
    transitions(data);
    ImGui::EndChild();
    if (change_) {
        session.later([&session, name = std::string(change_), path, data = std::move(data)] {
            session.notices().check(changeStates(session.document(), path, name, data));
        });
    }
}

}  // namespace mutt::shepherd::ui
