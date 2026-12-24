#include <algorithm>
#include <array>
#include <format>
#include <utility>

#include "mutt/basset/audio_settings.h"
#include "mutt/bernard/export.h"
#include "mutt/engine/engine.h"
#include "mutt/engine/window_settings.h"
#include "mutt/labrador/asset_manager.h"
#include "mutt/shepherd/project_settings.h"
#include "panels.h"

namespace mutt::shepherd::ui {
namespace {

using collie::Array;
using collie::Object;
using collie::Value;
using vizsla::ActionType;

constexpr const char* recordTitle = "Press a key";
constexpr std::array pages{"Project", "Window", "Time", "Rendering", "Resolution", "Physics", "Input", "Audio", "Languages", "Export"};
constexpr std::size_t mostCollisionLayers = 32;

// The window section is read before the engine starts, so its description is not in the registry of the engine.
const collie::TypeInfo* windowSettings() {
    static const auto registry = [] {
        auto created = std::make_unique<collie::TypeRegistry>();
        greyhound::registerCursorMode(*created);
        registerWindowSettings(*created);
        const auto finished = created->finish();
        MUTT_ASSERT_MSG(finished.ok(), "the window settings are not described correctly");
        return created;
    }();
    return registry->findByName("WindowSettings");
}

std::string freeName(const std::vector<std::string>& taken, const std::string& stem) {
    for (int number = 1;; ++number) {
        std::string name = number == 1 ? stem : std::format("{} {}", stem, number);
        if (std::ranges::find(taken, name) == taken.end()) {
            return name;
        }
    }
}

ActionType typeOf(const Object& action) {
    const Value* type = action.find("type");
    const std::string* name = type ? type->asString() : nullptr;
    return !name || *name == "button" ? ActionType::Button : *name == "axis" ? ActionType::Axis : ActionType::Vector;
}

Array& listIn(Object& object, std::string_view key) {
    Value* list = object.find(key);
    return *(list && list->asArray() ? list : &object.set(key, Array()))->asArray();
}

Object& objectIn(Object& object, std::string_view key) {
    Value* inner = object.find(key);
    return *(inner && inner->asObject() ? inner : &object.set(key, Object()))->asObject();
}

}  // namespace

void ProjectSettingsWindow::section(Session& session, const std::string& title, const std::string& name,
                                    const std::function<bool(Object&)>& edit) {
    const std::string key = "project.mutt/" + name;
    const Object* changed = session.changedData(key);
    const Value stored = session.engine().project().section(name);
    Object data = changed ? *changed : stored.asObject() ? *stored.asObject() : Object();
    if (edit(data)) {
        session.changeData(key, std::move(data), [&session, title, name](Object finished) {
            return changeSection(session.document(), "Change " + title, name, std::move(finished));
        });
    }
}

bool ProjectSettingsWindow::nameField(const char* id, const std::string& name, std::string& changed) {
    const ImGuiID control = ImGui::GetID(id);
    std::string text = renaming_ == control ? newName_ : name;
    if (ImGui::InputText(id, &text)) {
        renaming_ = control;
        newName_ = text;
    }
    if (!ImGui::IsItemDeactivated() || renaming_ != control) {
        return false;
    }
    renaming_ = 0;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || newName_ == name) {
        return false;
    }
    changed = newName_;
    return true;
}

void ProjectSettingsWindow::projectPage(Session& session) {
    const std::string key = "project.mutt";
    const Project& project = session.engine().project();
    Object data;
    if (const Object* changed = session.changedData(key)) {
        data = *changed;
    } else {
        data.set("name", project.name);
        data.set("startScene", project.startScene);
        data.set("identifier", project.identifier);
        data.set("saveVersion", project.saveVersion);
    }
    bool edited = false;
    std::string name = *data.find("name")->asString();
    ImGui::TextUnformatted("Name");
    if (ImGui::InputText("##project name", &name)) {
        data.set("name", name);
        edited = true;
    }
    const std::string scene = *data.find("startScene")->asString();
    ImGui::TextUnformatted("First scene");
    if (beginCombo("##first scene", scene.empty() ? "None" : scene.c_str())) {
        for (const labrador::AssetEntry* entry : session.engine().assets().entriesOfType("Scene")) {
            if (ImGui::Selectable(entry->path.c_str(), entry->path == scene)) {
                data.set("startScene", entry->path);
                edited = true;
            }
        }
        ImGui::EndCombo();
    }
    std::string identifier = *data.find("identifier")->asString();
    ImGui::TextUnformatted("Identifier");
    if (ImGui::InputTextWithHint("##identifier", "com.example.goodboy", &identifier)) {
        data.set("identifier", identifier);
        edited = true;
    }
    ImGui::SetItemTooltip("Names the folder with the saves of a player, who would lose them if it changed after a release");
    int saveVersion = static_cast<int>(*data.find("saveVersion")->asInt());
    ImGui::TextUnformatted("Version of saved games");
    if (ImGui::InputInt("##save version", &saveVersion)) {
        data.set("saveVersion", std::max(saveVersion, 1));
        edited = true;
    }
    ImGui::SetItemTooltip("Raise it when the content of saved games changes. Scripts can ask for it");
    if (edited) {
        session.changeData(key, std::move(data), [&session](const Object& finished) {
            return changeProject(session.document(), "Change Project", [&](Object& file) {
                for (const auto& [entry, value] : finished) {
                    // What is not set does not have to be in the file.
                    if ((entry == "identifier" && value == Value("")) || (entry == "saveVersion" && value == Value(1))) {
                        file.erase(entry);
                    } else {
                        file.set(entry, value);
                    }
                }
            });
        });
    }
}

bool ProjectSettingsWindow::layers(Session& session, Object& data, bool ordered, std::size_t most) {
    const std::vector<std::string> names = layerNames(data);
    const float button = ImGui::GetFrameHeight();
    const float gap = ImGui::GetStyle().ItemInnerSpacing.x;
    bool edited = false;
    for (std::size_t i = 0; i < names.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        if (ordered) {
            ImGui::Button("=", {button, 0});
            ImGui::SetItemTooltip("Drag to change the order");
            if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceNoPreviewTooltip)) {
                ImGui::SetDragDropPayload("LAYER", &i, sizeof(i));
                ImGui::EndDragDropSource();
            }
            if (ImGui::BeginDragDropTarget()) {
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("LAYER")) {
                    const std::size_t from = *static_cast<const std::size_t*>(payload->Data);
                    if (from < names.size()) {
                        moveLayer(data, from, i);
                        edited = true;
                    }
                }
                ImGui::EndDragDropTarget();
            }
            ImGui::SameLine(0.0f, gap);
        }
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
        if (std::string name; nameField("##layer", names[i], name)) {
            edited = session.notices().check(renameLayer(data, names[i], name)) || edited;
        }
        ImGui::SameLine(0.0f, gap);
        if (ordered) {
            bool vertical = isVerticalLayer(data, names[i]);
            if (ImGui::Checkbox("Sort by height", &vertical)) {
                setVerticalLayer(data, names[i], vertical);
                edited = true;
            }
            ImGui::SetItemTooltip("Whatever is lower in the world is drawn on top, for games seen from above");
            ImGui::SameLine(0.0f, gap);
            bool lit = isLitLayer(data, names[i]);
            if (ImGui::Checkbox("Lit", &lit)) {
                setLitLayer(data, names[i], lit);
                edited = true;
            }
            ImGui::SetItemTooltip("Lights change what is on this layer. Without this, it is always drawn as it is");
            ImGui::SameLine(0.0f, gap);
        }
        ImGui::BeginDisabled(names.size() == 1);
        if (ImGui::Button("x", {button, 0})) {
            edited = session.notices().check(removeLayer(data, names[i])) || edited;
        }
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("Remove. What is on this layer moves to the layer \"default\"");
        ImGui::PopID();
        if (edited) {
            return true;  // the rest of the list is out of date
        }
    }
    ImGui::BeginDisabled(names.size() >= most);
    if (ImGui::Button("Add layer")) {
        const Value* layers = data.find("layers");
        Array all = layers && layers->asArray() ? *layers->asArray() : Array(names.begin(), names.end());
        all.emplace_back(freeName(names, "layer"));
        data.set("layers", std::move(all));
        edited = true;
    }
    ImGui::EndDisabled();
    return edited;
}

bool ProjectSettingsWindow::interactions(Object& data) {
    const std::vector<std::string> names = layerNames(data);
    const int count = static_cast<int>(names.size());
    bool edited = false;
    ImGui::SeparatorText("Layers that interact");
    if (!ImGui::BeginTable("Interactions", count + 1, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollX,
                           {0, ImGui::GetFrameHeightWithSpacing() * static_cast<float>(count + 1) +
                                   ImGui::GetFontSize() * 7.0f})) {
        return false;
    }
    ImGui::TableSetupColumn("##layer", ImGuiTableColumnFlags_NoHide);
    for (const std::string& name : names) {
        ImGui::TableSetupColumn(name.c_str(), ImGuiTableColumnFlags_AngledHeader | ImGuiTableColumnFlags_WidthFixed,
                                ImGui::GetFrameHeight());
    }
    ImGui::TableAngledHeadersRow();
    for (int row = 0; row < count; ++row) {
        const std::string& a = names[static_cast<std::size_t>(row)];
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(a.c_str());
        // Each pair is shown once.
        for (int column = 0; column <= row; ++column) {
            const std::string& b = names[static_cast<std::size_t>(column)];
            ImGui::TableNextColumn();
            bool interact = layersInteract(data, a, b);
            if (ImGui::Checkbox(std::format("##{} and {}", a, b).c_str(), &interact)) {
                setLayersInteract(data, a, b, interact);
                edited = true;
            }
            ImGui::SetItemTooltip("%s and %s", a.c_str(), b.c_str());
        }
    }
    ImGui::EndTable();
    return edited;
}

bool ProjectSettingsWindow::inputChoice(const char* id, std::string& input, ActionType type) {
    bool edited = false;
    if (beginCombo(id, input.empty() ? "Add input" : input.c_str(), ImGuiComboFlags_HeightLarge)) {
        searchBox(search_);
        for (const std::string& name : inputNames(type)) {
            if (matchesSearch(name, search_) && ImGui::Selectable(name.c_str(), name == input)) {
                input = name;
                edited = true;
            }
        }
        ImGui::EndCombo();
    }
    return edited;
}

bool ProjectSettingsWindow::action(const std::string& name, Object& data) {
    const ActionType type = typeOf(data);
    const char* types[] = {"button", "axis", "vector"};
    const float gap = ImGui::GetStyle().ItemInnerSpacing.x;
    const float width = ImGui::GetFontSize() * 13.0f;
    bool edited = false;
    const char* chosen = types[static_cast<int>(type)];
    const char* const before = chosen;
    ImGui::SetNextItemWidth(width);
    if (beginCombo("Type", chosen)) {
        for (const char* choice : types) {
            if (ImGui::Selectable(choice, choice == before)) {
                chosen = choice;
            }
        }
        ImGui::EndCombo();
    }
    if (chosen != before) {
        data.set("type", chosen);
        // Inputs that the new type cannot have would be a mistake in the file.
        const std::vector<std::string> allowed = inputNames(typeOf(data));
        std::erase_if(listIn(data, "bindings"), [&](const Value& binding) {
            return binding.asString() ? std::ranges::find(allowed, *binding.asString()) == allowed.end()
                                      : typeOf(data) != ActionType::Axis;
        });
        return true;
    }
    Array& bindings = listIn(data, "bindings");
    const auto recordButton = [&](std::size_t binding, const char* half, ActionType recorded) {
        ImGui::SameLine(0.0f, gap);
        if (ImGui::Button(std::format("Press a key###record {}", half).c_str())) {
            recording_ = Recording{name, binding, half, recorded};
            openRecording_ = true;
        }
    };
    for (std::size_t i = 0; i < bindings.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        if (Object* pair = bindings[i].asObject()) {
            for (const char* half : {"negative", "positive"}) {
                const Value* value = pair->find(half);
                std::string input = value && value->asString() ? *value->asString() : std::string();
                ImGui::SetNextItemWidth(width);
                if (inputChoice(std::format("##{}", half).c_str(), input, ActionType::Button)) {
                    pair->set(half, input);
                    edited = true;
                }
                ImGui::SetItemTooltip("%s", half == std::string_view("negative") ? "Towards -1" : "Towards 1");
                recordButton(i, half, ActionType::Button);
                ImGui::SameLine(0.0f, gap * 2.0f);
            }
        } else {
            std::string input = bindings[i].asString() ? *bindings[i].asString() : std::string();
            ImGui::SetNextItemWidth(width);
            if (inputChoice("##input", input, type)) {
                bindings[i] = input;
                edited = true;
            }
            recordButton(i, "", type);
            ImGui::SameLine(0.0f, gap * 2.0f);
        }
        const bool removed = ImGui::Button("x", {ImGui::GetFrameHeight(), 0});
        ImGui::SetItemTooltip("Remove");
        ImGui::PopID();
        if (removed) {
            bindings.erase(bindings.begin() + static_cast<std::ptrdiff_t>(i));
            return true;
        }
    }
    std::string added;
    ImGui::SetNextItemWidth(width);
    if (inputChoice("##add", added, type)) {
        bindings.emplace_back(added);
        edited = true;
    }
    recordButton(bindings.size(), "", type);
    if (type == ActionType::Axis) {
        ImGui::SameLine(0.0f, gap);
        if (ImGui::Button("Add pair")) {
            Object pair;
            pair.set("negative", "key:Left");
            pair.set("positive", "key:Right");
            bindings.emplace_back(std::move(pair));
            edited = true;
        }
        ImGui::SetItemTooltip("One input for each direction");
    }
    return edited;
}

bool ProjectSettingsWindow::contexts(Session& session, Object& data) {
    const std::vector<std::string> names = contextNames(data);
    if (std::ranges::find(names, context_) == names.end()) {
        context_ = names.front();
    }
    bool edited = false;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 13.0f);
    if (beginCombo("Context", context_.c_str())) {
        for (const std::string& name : names) {
            if (ImGui::Selectable(name.c_str(), name == context_)) {
                context_ = name;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("A set of actions. \"default\" is always active, and scripts turn others on. \"ui\" is for menus");
    ImGui::SameLine();
    if (ImGui::Button("Add context")) {
        const std::string name = freeName(names, "context");
        edited = session.notices().check(addContext(data, name));
        context_ = name;
    }
    if (context_ == vizsla::defaultContext || context_ == vizsla::uiContext) {
        return edited;
    }
    ImGui::SameLine();
    const bool removed = ImGui::Button("Remove context");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 13.0f);
    if (std::string name; nameField("Name##context", context_, name) &&
                          session.notices().check(renameContext(data, context_, name))) {
        context_ = name;
        edited = true;
    }
    Object& context = *data.find("contexts")->asObject()->find(context_)->asObject();
    constexpr std::pair<const char*, const char*> choices[] = {{"nothing", "Lets every input through"},
                                                               {"bound", "Keeps the inputs that it uses"},
                                                               {"all", "Keeps every input"}};
    const Value* stored = context.find("blocks");
    const std::string blocks = stored && stored->asString() ? *stored->asString() : "bound";
    const auto chosen = std::ranges::find(choices, blocks, [](const auto& choice) { return std::string(choice.first); });
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 13.0f);
    if (beginCombo("Contexts below", chosen == std::end(choices) ? blocks.c_str() : chosen->second)) {
        for (const auto& [value, label] : choices) {
            if (ImGui::Selectable(label, value == blocks)) {
                context.set("blocks", value);
                edited = true;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("What contexts that were turned on before receive");
    if (removed) {
        edited = session.notices().check(removeContext(data, context_)) || edited;
        context_ = vizsla::defaultContext;
    }
    return edited;
}

bool ProjectSettingsWindow::audioPage(Session& session, Object& data) {
    const auto settings = basset::readAudioSettings(data);
    if (!settings) {
        ImGui::TextWrapped("%s", settings.error().text().c_str());
        return false;
    }
    bool edited = false;
    const float width = ImGui::GetFontSize() * 13.0f;
    ImGui::SetNextItemWidth(width);
    if (int voices = settings->voices; ImGui::SliderInt("Voices", &voices, 1, 256, "%d", ImGuiSliderFlags_AlwaysClamp)) {
        data.set("voices", voices);
        edited = true;
    }
    ImGui::SetItemTooltip("How many sounds can be heard at once, besides music");
    if (bool mute = settings->muteWhenUnfocused; ImGui::Checkbox("Silent while another window is in use", &mute)) {
        data.set("muteWhenUnfocused", mute);
        edited = true;
    }
    ImGui::SeparatorText("Groups");
    const auto entryOf = [&](const std::string& name) -> Object& { return objectIn(objectIn(data, "groups"), name); };
    for (const auto& [name, group] : settings->groups) {
        ImGui::PushID(name.c_str());
        ImGui::SetNextItemWidth(width);
        ImGui::BeginDisabled(isBuiltInGroup(name));
        std::string newName;
        const bool renamed = nameField("##group", name, newName);
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::SetNextItemWidth(width);
        if (float volume = group.volume;
            ImGui::SliderFloat("##volume", &volume, 0.0f, 1.0f, "Volume %.2f", ImGuiSliderFlags_AlwaysClamp)) {
            entryOf(name).set("volume", volume);
            edited = true;
        }
        ImGui::SameLine();
        if (bool plays = group.playsWhilePaused; ImGui::Checkbox("In a pause", &plays)) {
            entryOf(name).set("playsWhilePaused", plays);
            edited = true;
        }
        ImGui::SetItemTooltip("Goes on while the game is paused");
        bool removed = false;
        if (!isBuiltInGroup(name)) {
            ImGui::SameLine();
            removed = ImGui::Button("x", {ImGui::GetFrameHeight(), 0});
            ImGui::SetItemTooltip("Remove. Sounds that still use this group cannot be played");
        }
        ImGui::PopID();
        if (removed) {
            objectIn(data, "groups").erase(name);
            return true;
        }
        if (renamed) {
            return session.notices().check(renameGroup(data, name, newName)) || edited;
        }
    }
    if (ImGui::Button("Add group")) {
        std::vector<std::string> names;
        for (const auto& [name, group] : settings->groups) {
            names.push_back(name);
        }
        entryOf(freeName(names, "group")).set("volume", 1.0);
        edited = true;
    }
    return edited;
}

bool ProjectSettingsWindow::inputPage(Session& session, Object& data) {
    bool edited = false;
    const Value* stored = data.find("deadZone");
    auto deadZone = stored && stored->isNumber() ? static_cast<float>(stored->number()) : vizsla::InputSettings{}.deadZone;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 13.0f);
    if (ImGui::SliderFloat("Dead zone", &deadZone, 0.0f, 0.9f, "%.2f", ImGuiSliderFlags_AlwaysClamp)) {
        data.set("deadZone", deadZone);
        edited = true;
    }
    ImGui::SetItemTooltip("How far a stick has to move before it counts");
    ImGui::SeparatorText("Actions");
    edited = contexts(session, data) || edited;
    Object actions = actionsOf(data, context_);
    // Actions that menus need. The project can only give them other inputs.
    const Object fixed = context_ == vizsla::uiContext ? actionsOf(Object(), context_) : Object();
    ImGui::PushID(context_.c_str());
    std::vector<std::string> names;
    for (const auto& entry : actions) {
        names.push_back(entry.first);
    }
    for (const std::string& name : names) {
        ImGui::PushID(name.c_str());
        const bool unfolded = ImGui::TreeNodeEx("##open", ImGuiTreeNodeFlags_AllowOverlap | ImGuiTreeNodeFlags_FramePadding);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 13.0f);
        std::string newName;
        ImGui::BeginDisabled(fixed.contains(name));
        const bool renamed = nameField("##action", name, newName);
        ImGui::SameLine();
        const bool removed = ImGui::Button("Remove");
        ImGui::EndDisabled();
        if (unfolded) {
            if (Object* item = actions.find(name)->asObject(); item && action(name, *item)) {
                edited = true;
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
        if (removed) {
            actions.erase(name);
            edited = true;
        } else if (renamed && newName.empty()) {
            session.notices().warn("an action needs a name");
        } else if (renamed && actions.contains(newName)) {
            session.notices().warn(std::format("there is already an action \"{}\"", newName));
        } else if (renamed) {
            Object kept;  // in the same order
            for (const auto& [key, value] : actions) {
                kept.set(key == name ? newName : key, value);
            }
            actions = std::move(kept);
            edited = true;
        }
    }
    if (ImGui::Button("Add action")) {
        Object item;
        item.set("type", "button");
        item.set("bindings", Array());
        actions.set(freeName(names, "action"), std::move(item));
        edited = true;
    }

    // Records an input in place of a binding, or as a new one.
    if (std::exchange(openRecording_, false)) {
        ImGui::OpenPopup(recordTitle);
    } else if (recording_ && beginDialog(recordTitle)) {
        dialogText(recording_->type == ActionType::Vector ? "Move a stick of a gamepad."
                                                          : "Press a key, a mouse button, or something on a gamepad.");
        const bool cancelled = dialogButton("Cancel");
        const bool overButton = ImGui::IsItemHovered();
        const auto input = overButton ? std::nullopt : recordedInput(session.platform().events(), recording_->type);
        Value* item = input ? actions.find(recording_->action) : nullptr;
        if (item && item->asObject()) {
            Array& bindings = listIn(*item->asObject(), "bindings");
            if (recording_->binding >= bindings.size()) {
                bindings.emplace_back(*input);
            } else if (Object* pair = bindings[recording_->binding].asObject()) {
                pair->set(recording_->half, *input);
            } else {
                bindings[recording_->binding] = *input;
            }
            edited = true;
        }
        if (cancelled || input) {
            recording_.reset();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (edited) {
        setActionsOf(data, context_, std::move(actions));
    }
    ImGui::PopID();
    return edited;
}

bool ProjectSettingsWindow::exportPage(Session& session, Object& data) {
    const auto settings = bernard::readExportSettings(data);
    if (!settings) {
        // Written by hand. Changing any other value would keep the mistake.
        ImGui::TextWrapped("%s", settings.error().text().c_str());
        return false;
    }
    bool edited = false;
    const auto text = [&](const char* label, const char* id, const char* key, const std::string& value, const char* hint) {
        std::string changed;
        ImGui::TextUnformatted(label);
        if (finishedText(id, value, changed, hint)) {
            data.set(key, changed);
            edited = true;
        }
    };
    text("Version", "##version", "version", settings->version, nullptr);
    text("Copyright", "##copyright", "copyright", settings->copyright, "\xC2\xA9 2027 Example Studio");
    ImGui::TextUnformatted("Icon, a square PNG with at least 512 pixels");
    if (beginCombo("##icon", settings->icon.empty() ? "The engine's own" : settings->icon.c_str())) {
        if (ImGui::Selectable("The engine's own", settings->icon.empty())) {
            data.erase("icon");
            edited = true;
        }
        for (const labrador::AssetEntry* entry : session.engine().assets().entriesOfType("Texture")) {
            if (ImGui::Selectable(entry->path.c_str(), entry->path == settings->icon)) {
                data.set("icon", entry->path);
                edited = true;
            }
        }
        ImGui::EndCombo();
    }
    if (bool archive = settings->archive; ImGui::Checkbox("All assets in one file", &archive)) {
        data.set("archive", archive);
        edited = true;
    }
    if (bool all = settings->includeAll; ImGui::Checkbox("Also assets that nothing refers to", &all)) {
        data.set("include", all ? "all" : "used");
        edited = true;
    }
    ImGui::SeparatorText("Always included files and folders");
    Array always;
    for (const std::string& path : settings->alwaysInclude) {
        always.emplace_back(path);
    }
    for (std::size_t i = 0; i < always.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 24.0f);
        std::string changed;
        bool listed = finishedText("##path", *always[i].asString(), changed);
        if (listed && !changed.starts_with("res://")) {
            session.notices().warn("a file or folder of the project starts with res://");
            listed = false;
        } else if (listed) {
            always[i] = changed;
        }
        ImGui::SameLine();
        if (ImGui::Button("x", {ImGui::GetFrameHeight(), 0})) {
            always.erase(always.begin() + static_cast<std::ptrdiff_t>(i));
            listed = true;
        }
        ImGui::PopID();
        if (listed) {
            data.set("alwaysInclude", std::move(always));
            return true;
        }
    }
    if (ImGui::Button("Add path")) {
        always.emplace_back("res://");
        data.set("alwaysInclude", std::move(always));
        return true;
    }
    ImGui::SetItemTooltip("For assets that scripts load by a name made of several parts");
    return edited;
}

bool ProjectSettingsWindow::languagesPage(Session& session, Object& data) {
    const labrador::AssetManager& assets = session.engine().assets();
    const float unit = ImGui::GetFontSize();
    const float gap = ImGui::GetStyle().ItemInnerSpacing.x;
    // Returns whether another file was chosen.
    const auto chooseFile = [&](const char* id, std::string& file) {
        bool changed = false;
        ImGui::SetNextItemWidth(unit * 20.0f);
        if (beginCombo(id, file.empty() ? "Choose a string table" : file.c_str())) {
            const auto entries = assets.entriesOfType(papillon::StringTable::assetTypeName);
            if (entries.empty()) {
                ImGui::TextDisabled("Create one with + in the Assets panel");
            }
            for (const labrador::AssetEntry* entry : entries) {
                if (ImGui::Selectable(entry->path.c_str(), entry->path == file)) {
                    file = entry->path;
                    changed = true;
                }
            }
            ImGui::EndCombo();
        }
        return changed;
    };
    const std::string chosen = defaultLanguage(data);
    for (const Language& language : languagesOf(data)) {
        ImGui::PushID(language.name.c_str());
        bool edited = false;
        if (ImGui::RadioButton("##default", language.name == chosen) && language.name != chosen) {
            data.set("default", language.name);
            edited = true;
        }
        ImGui::SetItemTooltip("The default language. It is used if the game does not have the one of the player, and for "
                              "texts that are missing");
        ImGui::SameLine(0.0f, gap);
        ImGui::SetNextItemWidth(unit * 6.0f);
        if (std::string name; nameField("##language", language.name, name)) {
            edited = session.notices().check(renameLanguage(data, language.name, name)) || edited;
        }
        ImGui::SameLine(0.0f, gap);
        std::string file = currentPath(session.document(), language.file);
        if (!edited && chooseFile("##file", file)) {
            if (const auto reference = referenceTo(session.document(), file)) {
                Object value;
                value.set("$asset", reference->id.toString());
                value.set("path", reference->path);
                objectIn(data, "languages").set(language.name, std::move(value));
                edited = true;
            }
        }
        ImGui::SameLine(0.0f, gap);
        if (ImGui::Button("x", {ImGui::GetFrameHeight(), 0})) {
            removeLanguage(data, language.name);
            edited = true;
        }
        ImGui::SetItemTooltip("Remove. The file stays");
        ImGui::PopID();
        if (edited) {
            return true;  // the rest of the list is out of date
        }
    }
    ImGui::SeparatorText("Add a language");
    ImGui::SetNextItemWidth(unit * 6.0f);
    ImGui::InputTextWithHint("##new language", "pt-BR", &language_);
    ImGui::SetItemTooltip("A short name, as in \"en\" for English, or \"pt-BR\" for Portuguese as in Brazil");
    ImGui::SameLine(0.0f, gap);
    chooseFile("##new file", strings_);
    ImGui::SameLine(0.0f, gap);
    ImGui::BeginDisabled(language_.empty() || strings_.empty());
    const bool pressed = ImGui::Button("Add language");
    ImGui::EndDisabled();
    if (!pressed) {
        return false;
    }
    const auto reference = referenceTo(session.document(), strings_);
    if (!reference || !session.notices().check(addLanguage(data, {language_, *reference}))) {
        return false;
    }
    language_.clear();
    strings_.clear();
    return true;
}

void ProjectSettingsWindow::show(std::string_view page) {
    open = true;
    const auto found = std::ranges::find(pages, page);
    page_ = found == pages.end() ? page_ : static_cast<int>(found - pages.begin());
    ImGui::SetWindowFocus("Project settings");
}

void ProjectSettingsWindow::draw(Session& session) {
    if (!open) {
        recording_.reset();
        return;
    }
    const float unit = ImGui::GetFontSize();
    ImGui::SetNextWindowSize({unit * 54.0f, unit * 32.0f}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, {0.5f, 0.5f});
    if (!ImGui::Begin("Project settings", &open, ImGuiWindowFlags_NoDocking)) {
        ImGui::End();
        return;
    }
    ImGui::BeginChild("Pages", {unit * 9.0f, 0}, ImGuiChildFlags_Borders);
    for (int i = 0; i < static_cast<int>(pages.size()); ++i) {
        if (ImGui::Selectable(pages[static_cast<std::size_t>(i)], page_ == i)) {
            page_ = i;
        }
    }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("Page", {0, 0}, ImGuiChildFlags_Borders);
    const collie::TypeRegistry& registry = session.engine().registry();
    const auto plain = [&](const char* title, const char* name, const collie::TypeInfo* type) {
        section(session, title, name, [&](Object& data) { return controls_.drawData(session, *type, data); });
    };
    ImGui::PushID(page_);
    switch (page_) {
        case 0: projectPage(session); break;
        case 1: plain("Window", "window", windowSettings()); break;
        case 2: plain("Time", "time", registry.findByName("TimeSettings")); break;
        case 3:
            section(session, "Rendering", "rendering", [&](Object& data) {
                const std::string_view hidden[] = {"layers", "resolution"};
                bool edited = controls_.drawData(session, *registry.findByName("RenderingSettings"), data, hidden);
                ImGui::SeparatorText("Layers, from back to front");
                edited = layers(session, data, true, ~std::size_t{0}) || edited;
                return edited;
            });
            break;
        case 4:
            section(session, "Resolution", "rendering", [&](Object& data) {
                const std::string_view hidden[] = {"pixelsPerUnit", "layers", "defaultFont", "fallbackFonts"};
                return controls_.drawData(session, *registry.findByName("RenderingSettings"), data, hidden);
            });
            break;
        case 5:
            section(session, "Physics", "physics", [&](Object& data) {
                const std::string_view hidden[] = {"layers", "ignore"};
                bool edited = controls_.drawData(session, *registry.findByName("PhysicsSettings"), data, hidden);
                ImGui::SeparatorText("Collision layers");
                edited = layers(session, data, false, mostCollisionLayers) || edited;
                edited = interactions(data) || edited;
                return edited;
            });
            break;
        case 7:
            section(session, "Audio", "audio", [&](Object& data) { return audioPage(session, data); });
            break;
        case 8:
            section(session, "Languages", "localization", [&](Object& data) { return languagesPage(session, data); });
            break;
        case 9:
            section(session, "Export", "export", [&](Object& data) { return exportPage(session, data); });
            break;
        default:
            section(session, "Input", "input", [&](Object& data) { return inputPage(session, data); });
            break;
    }
    ImGui::PopID();
    ImGui::Spacing();
    ImGui::TextDisabled(page_ == 9 ? "Changes apply to the next export."
                                   : "Changes apply the next time the game is played.");
    ImGui::EndChild();
    ImGui::End();
}

// --- Preferences ---

bool PreferencesWindow::draw(Preferences& preferences) {
    if (!open) {
        return false;
    }
    bool changed = false;
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, {0.5f, 0.5f});
    if (ImGui::Begin("Preferences", &open, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_AlwaysAutoResize)) {
        const float width = ImGui::GetFontSize() * 26.0f;
        ImGui::TextUnformatted("Command that opens scripts");
        ImGui::SetNextItemWidth(width);
        ImGui::InputTextWithHint("##command", "code -g {file}:{line}", &preferences.scriptCommand);
        changed |= ImGui::IsItemDeactivatedAfterEdit();
        ImGui::TextDisabled("Without one, the system chooses a program.");
        ImGui::Spacing();
        ImGui::TextUnformatted("Stop scripts that take longer than");
        ImGui::SetNextItemWidth(width);
        ImGui::InputFloat("##limit", &preferences.scriptTimeLimit, 0.0f, 0.0f,
                          preferences.scriptTimeLimit > 0.0f ? "%.1f seconds" : "never");
        preferences.scriptTimeLimit = std::clamp(preferences.scriptTimeLimit, 0.0f, 3600.0f);
        changed |= ImGui::IsItemDeactivatedAfterEdit();
        ImGui::TextDisabled("0 turns this off. A script without an end then stops the editor as well.");
        ImGui::Spacing();
        ImGui::TextUnformatted("Copy unsaved work for recovery every");
        ImGui::SetNextItemWidth(width);
        ImGui::InputFloat("##recovery", &preferences.recoveryInterval, 0.0f, 0.0f,
                          preferences.recoveryInterval > 0.0f ? "%.0f seconds" : "never");
        preferences.recoveryInterval = std::clamp(preferences.recoveryInterval, 0.0f, 3600.0f);
        changed |= ImGui::IsItemDeactivatedAfterEdit();
        ImGui::TextDisabled("The copies are offered if the editor did not close the project itself.");
    }
    ImGui::End();
    return changed;
}

}  // namespace mutt::shepherd::ui
