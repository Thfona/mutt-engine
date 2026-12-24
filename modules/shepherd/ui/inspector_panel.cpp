#include <algorithm>
#include <cfloat>
#include <format>
#include <map>
#include <utility>

#include "mutt/collie/registry.h"
#include "mutt/dalmatian/material.h"
#include "mutt/dalmatian/texture.h"
#include "mutt/engine/engine.h"
#include "mutt/labrador/asset_manager.h"
#include "mutt/shepherd/asset_commands.h"
#include "mutt/shepherd/asset_data.h"
#include "panels.h"

namespace mutt::shepherd::ui {

using collie::Kind;
using collie::Property;
using collie::Var;
using corgi::GameObject;

using corgi::PrefabDifference;

std::vector<const PrefabDifference*> InspectorPanel::differencesOf(Session& session, const ComponentGroup& group,
                                                                   const std::string& property) const {
    std::vector<const PrefabDifference*> result;
    for (const ComponentGroup::Target& target : group.targets) {
        const GameObject* instance = session.game() ? nullptr : instanceOf(session.document(), target.object);
        if (!instance) {
            continue;
        }
        const Id64 component = group.isTransform ? Id64{} : target.component;
        for (const PrefabDifference& difference : session.differences(instance->fileId())) {
            const bool added = difference.kind == PrefabDifference::Kind::AddedComponent && property == "enabled";
            const bool changed = difference.kind == PrefabDifference::Kind::Property && difference.property == property;
            if (difference.object == target.object && difference.component == component && (added || changed)) {
                result.push_back(&difference);
            }
        }
    }
    return result;
}

bool isCode(std::string_view assetType) {
    return assetType == "Script" || assetType == dalmatian::Shader::assetTypeName ||
           assetType == dalmatian::ShaderInclude::assetTypeName;
}

namespace {

// Beside the control that was drawn last.
void drawPrefabMark(float alpha = 1.0f) {
    const ImVec2 low = ImGui::GetItemRectMin();
    const float width = std::max(2.0f, ImGui::GetFontSize() * 0.15f);
    ImGui::GetWindowDrawList()->AddRectFilled({low.x - width * 2.0f, low.y}, {low.x - width, ImGui::GetItemRectMax().y},
                                              ImGui::GetColorU32(Colors::prefab, alpha));
}

}  // namespace

void InspectorPanel::prefabMark(Session& session, const std::vector<const PrefabDifference*>& differences) {
    if (differences.empty()) {
        return;
    }
    drawPrefabMark();
    if (ImGui::BeginPopupContextItem("Prefab menu")) {
        prefabItems(session, differences);
        ImGui::EndPopup();
    }
}

void InspectorPanel::prefabItems(Session& session, const std::vector<const PrefabDifference*>& differences) {
    if (ImGui::MenuItem("Revert")) {
        for (const PrefabDifference* difference : differences) {
            if (const GameObject* instance = instanceOf(session.document(), difference->object)) {
                session.revert(instance->fileId(), {*difference});
            }
        }
    }
    const GameObject* instance = instanceOf(session.document(), differences.front()->object);
    if (differences.size() == 1 && instance) {
        applyItem(session, *instance, *differences.front());
    } else {
        ImGui::MenuItem("Apply to prefab", nullptr, false, false);  // several objects cannot all give it their value
    }
}

void applyItem(Session& session, const GameObject& instance, const PrefabDifference& difference) {
    const std::vector<std::string> paths = prefabPathsOf(instance, difference);
    if (paths.size() < 2) {
        if (ImGui::MenuItem("Apply to prefab")) {
            session.apply(instance.fileId(), {difference});
        }
    } else if (ImGui::BeginMenu("Apply to prefab")) {
        for (std::size_t level = paths.size(); level-- > 0;) {
            ImGui::PushID(static_cast<int>(level));
            if (ImGui::MenuItem(nameOf(paths[level]).c_str())) {
                session.apply(instance.fileId(), {difference}, level);
            }
            ImGui::PopID();
        }
        ImGui::EndMenu();
    }
}

void InspectorPanel::drawInstance(Session& session, const GameObject& object) {
    const GameObject* instance = session.game() ? nullptr : instanceOf(session.document(), object.fileId());
    if (!instance) {
        return;
    }
    const Id64 id = instance->fileId();
    const Session::Differences& all = session.differences(id);
    if (instance == &object) {
        const std::string path = prefabPathOf(object);
        ImGui::AlignTextToFramePadding();
        ImGui::PushStyleColor(ImGuiCol_Text, Colors::prefab);
        ImGui::TextUnformatted(path.empty() ? "Instance of a missing prefab" : ("Instance of " + nameOf(path)).c_str());
        ImGui::PopStyleColor();
        ImGui::BeginDisabled(path.empty());
        if (ImGui::Button("Open prefab")) {
            session.opening = Session::OpenRequest{path};
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(all.empty());
        if (ImGui::Button("Revert all")) {
            session.revert(id, all);
        }
        ImGui::SameLine();
        if (ImGui::Button("Apply all")) {
            session.apply(id, all);
        }
        ImGui::EndDisabled();
    }
    // What is not there any more has no control of its own.
    int number = 0;
    for (const PrefabDifference& difference : all) {
        const bool component = difference.kind == PrefabDifference::Kind::RemovedComponent;
        if (difference.object != object.fileId() || (!component && difference.kind != PrefabDifference::Kind::RemovedObject)) {
            continue;
        }
        ImGui::PushID(number++);
        ImGui::Selectable(("Removed " + (component ? collie::labelFor(difference.name) : difference.name)).c_str());
        ImGui::SetItemTooltip("Right-click to bring it back, or to remove it from the prefab");
        prefabMark(session, {&difference});
        ImGui::PopID();
    }
}

void InspectorPanel::drawProperty(Session& session, const ComponentGroup& group, const Property& property) {
    const PropertyDrawer::Values values = propertyValues(session.objects(), group, property);
    if (values.empty()) {
        return;
    }
    ImGui::PushID(property.name.c_str());
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    const bool differs = std::ranges::any_of(values, [&](const Var& value) { return value != property.defaultValue; });
    const bool foldable = property.type.kind == Kind::Struct || property.type.kind == Kind::Array;
    bool open = true;
    ImGui::AlignTextToFramePadding();
    if (foldable) {
        open = ImGui::TreeNodeEx("##fold", ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_NoTreePushOnOpen);
        ImGui::SameLine(0.0f, 0.0f);
    }
    if (differs && isPartOfScene(property)) {
        boldText(property.label);
    } else {
        ImGui::TextUnformatted(property.label.c_str());
    }
    if (!property.tooltip.empty()) {
        ImGui::SetItemTooltip("%s", property.tooltip.c_str());
    }
    const bool own = group.own && group.own->findProperty(property.name) == &property;
    const std::string name = (own ? "properties." : "") + property.name;
    if (const auto differences = differencesOf(session, group, name); !differences.empty()) {
        prefabMark(session, differences);
    } else if (group.targets.size() == 1 && !session.game()) {
        // An outer prefab says it, and not the one that the object comes from.
        const auto& target = group.targets.front();
        const GameObject* instance = instanceOf(session.document(), target.object);
        const std::string prefab = !instance ? std::string()
                                             : session.changedIn(instance->fileId(), target.object,
                                                                 group.isTransform ? Id64{} : target.component, name);
        if (!prefab.empty()) {
            drawPrefabMark(0.45f);
            ImGui::SetItemTooltip("Changed in %s", nameOf(prefab).c_str());
        }
    }
    ImGui::TableNextColumn();
    if (open) {
        ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x);
        ImGui::BeginDisabled(property.readOnly);
        if (const PropertyDrawer::Edit edit = controls_.control(session, property, property.type, values)) {
            session.change("Change " + property.label, [&](CommandScope& scope) {
                changeProperty(scope, session.objects(), group, property, *edit);
            });
        }
        ImGui::EndDisabled();
        ImGui::PopItemWidth();
    } else {
        ImGui::TextDisabled("...");
    }
    ImGui::TableNextColumn();
    if (differs && isPartOfScene(property) && resetButton("##reset")) {
        session.change("Reset " + property.label,
                       [&](CommandScope& scope) { resetProperty(scope, group, property); });
    }
    ImGui::PopID();
}

void InspectorPanel::drawComponent(Session& session, const ComponentGroup& group) {
    const float size = ImGui::GetFrameHeight();
    const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    const std::string& title = group.title;
    // The space is for the box that switches the component on and off.
    const std::string header = (group.isTransform ? "" : "   ") + title + "###header";
    const bool open = ImGui::CollapsingHeader(header.c_str(),
                                              ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_AllowOverlap);
    const bool playing = session.game() != nullptr;
    const auto fromPrefab = group.isTransform ? std::vector<const PrefabDifference*>()
                                              : differencesOf(session, group, "enabled");
    if (!fromPrefab.empty()) {
        drawPrefabMark();
    }
    if (!group.isTransform && !playing && ImGui::BeginPopupContextItem("Component menu")) {
        if (ImGui::MenuItem("Remove component")) {
            session.later([&session, group] {
                CommandScope edit(session.document(), "Remove " + group.title);
                removeComponents(edit, group);
                session.notices().check(edit.commit());
            });
        }
        if (!fromPrefab.empty()) {
            prefabItems(session, fromPrefab);
        }
        ImGui::EndPopup();
    }
    if (group.type && !group.type->description.empty()) {
        ImGui::SetItemTooltip("%s", group.type->description.c_str());
    }
    if (!group.isTransform) {
        ImGui::SameLine(ImGui::GetTreeNodeToLabelSpacing() + ImGui::GetStyle().WindowPadding.x * 0.5f);
        const std::vector<bool> enabled = enabledValues(session.objects(), group);
        bool on = !enabled.empty() && enabled.back();
        ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, std::ranges::find(enabled, !on) != enabled.end());
        const ImVec2 padding = ImGui::GetStyle().FramePadding;
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + padding.y - 1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {1.0f, 1.0f});
        if (ImGui::Checkbox("##enabled", &on)) {
            session.change((on ? "Enable " : "Disable ") + title,
                           [&](CommandScope& edit) { setEnabled(edit, group, on); });
        }
        ImGui::PopStyleVar();
        ImGui::PopItemFlag();
        ImGui::SetItemTooltip("Enabled");
        ImGui::SameLine(right - size);
        ImGui::BeginDisabled(playing);
        if (ImGui::Button("x", {size, 0})) {
            ImGui::OpenPopup("Remove");
        }
        ImGui::SetItemTooltip("Remove component");
        ImGui::EndDisabled();
        if (ImGui::BeginPopup("Remove")) {
            if (ImGui::MenuItem(("Remove " + title).c_str())) {
                session.later([&session, group, title] {
                    CommandScope edit(session.document(), "Remove " + title);
                    removeComponents(edit, group);
                    session.notices().check(edit.commit());
                });
            }
            ImGui::EndPopup();
        }
    }
    if (!open) {
        return;
    }
    if (!group.type) {
        ImGui::PushTextWrapPos();
        ImGui::TextDisabled("This editor does not know this component. It cannot be edited, and is kept when saving.");
        ImGui::PopTextWrapPos();
        return;
    }
    if (ImGui::BeginTable("Properties", 3, ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.42f);
        ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.58f);
        ImGui::TableSetupColumn("Reset", ImGuiTableColumnFlags_WidthFixed, size);
        for (const Property& property : group.type->properties) {
            // Others, such as the velocity of a body, only mean something while the game runs.
            if (isPartOfScene(property) || playing) {
                drawProperty(session, group, property);
            }
        }
        if (group.own) {
            // They can have the same names as those above.
            ImGui::PushID("own");
            for (const Property& property : group.own->properties) {
                drawProperty(session, group, property);
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (playing) {
        return;
    }
    for (const std::string& name : unusedProperties(session.objects(), group)) {
        ImGui::PushID(name.c_str());
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s (unused)", name.c_str());
        ImGui::SetItemTooltip("The script no longer declares this property. Its value stays in the file until it is removed.");
        ImGui::SameLine(right - size);
        if (ImGui::Button("x", {size, 0})) {
            session.later([&session, group, name] {
                CommandScope edit(session.document(), "Remove " + name);
                removeUnusedProperty(edit, group, name);
                session.notices().check(edit.commit());
            });
        }
        ImGui::SetItemTooltip("Remove this value");
        ImGui::PopID();
    }
}

void InspectorPanel::drawObjects(Session& session, const std::vector<Id64>& objects) {
    const SceneObjects& document = session.objects();
    const GameObject& last = *document.find(objects.back());
    const auto mixed = [&](auto value) {
        return std::ranges::any_of(objects, [&](Id64 id) { return value(*document.find(id)) != value(last); });
    };
    const auto setAll = [&](const char* name, const char* property, const Var& value) {
        session.change(name, [&](CommandScope& edit) {
            for (const Id64 id : objects) {
                edit.object(id).set(property, value);
            }
        });
    };
    const auto check = [&](const char* label, const char* name, const char* property, auto value) {
        bool on = value(last);
        ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, mixed(value));
        if (ImGui::Checkbox(label, &on)) {
            setAll(name, property, on);
        }
        ImGui::PopItemFlag();
        ComponentGroup group;
        group.isTransform = true;
        for (const Id64 id : objects) {
            group.targets.push_back({id, {}});
        }
        ImGui::PushID(property);
        prefabMark(session, differencesOf(session, group, property));
        ImGui::PopID();
    };
    check("##active", "Change Active", "active", [](const GameObject& object) { return object.active(); });
    ImGui::SetItemTooltip("Active");
    ImGui::SameLine();
    const bool differentNames = mixed([](const GameObject& object) { return object.name(); });
    std::string name = differentNames ? std::string() : last.name();
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (textField("##name", name, false, differentNames ? PropertyDrawer::mixedText : nullptr)) {
        setAll("Rename", "name", name);
    }
    check("Run while paused", "Change Run While Paused", "runWhilePaused",
          [](const GameObject& object) { return object.runWhilePaused(); });
    if (std::ranges::none_of(objects, [&](Id64 id) { return document.find(id)->parent() != nullptr; })) {
        check("Persistent", "Change Persistent", "persistent",
              [](const GameObject& object) { return object.persistent(); });
        ImGui::SetItemTooltip("Kept when the scene changes");
    }
    if (objects.size() > 1) {
        ImGui::TextDisabled("%d objects", static_cast<int>(objects.size()));
    } else if (const std::string problem = problemOf(last); !problem.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, Colors::warning);
        ImGui::PushTextWrapPos();
        ImGui::TextUnformatted(problem.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
    }
    if (objects.size() == 1) {
        drawInstance(session, last);
    }
    ImGui::Spacing();
}

void InspectorPanel::drawAddComponent(Session& session, const std::vector<Id64>& objects) {
    const float width = ImGui::GetContentRegionAvail().x;
    ImGui::Spacing();
    if (ImGui::Button("Add component", {width, 0})) {
        ImGui::OpenPopup("Components");
    }
    ImGui::SetNextWindowSize({std::max(width, ImGui::GetFontSize() * 16.0f), ImGui::GetFontSize() * 24.0f});
    if (!ImGui::BeginPopup("Components")) {
        return;
    }
    searchBox(search_);
    ImGui::BeginChild("List");
    std::string chosen;
    std::string script;
    std::string category;
    for (const ComponentChoice& choice : componentChoices(session.engine().registry())) {
        // Scripts are offered by their files below.
        if (choice.name == "Script" || !matchesSearch(collie::labelFor(choice.name), search_)) {
            continue;
        }
        if (choice.category != category) {
            category = choice.category;
            ImGui::SeparatorText(category.c_str());
        }
        if (ImGui::Selectable(collie::labelFor(choice.name).c_str())) {
            chosen = choice.name;
        }
        if (!choice.description.empty()) {
            ImGui::SetItemTooltip("%s", choice.description.c_str());
        }
    }
    bool first = true;
    for (const labrador::AssetEntry* entry : session.engine().assets().entriesOfType("Script")) {
        if (matchesSearch(entry->path, search_)) {
            if (std::exchange(first, false)) {
                ImGui::SeparatorText("Scripts");
            }
            if (ImGui::Selectable(entry->path.c_str())) {
                chosen = "Script";
                script = entry->path;
            }
        }
    }
    ImGui::EndChild();
    if (!chosen.empty()) {
        ImGui::CloseCurrentPopup();
        session.later([&session, objects, chosen, script] {
            const auto countOf = [&] {
                std::map<std::string, int> counts;
                for (const auto* component : session.document().find(objects.back())->allComponents()) {
                    ++counts[std::string(component->typeName())];
                }
                return counts;
            };
            const auto before = countOf();
            CommandScope edit(session.document(), "Add " + collie::labelFor(chosen));
            for (const Id64 id : objects) {
                auto object = edit.object(id);
                const Id64 component = object.addComponent(chosen);
                if (!script.empty() && !edit.error()) {
                    object.set(component, "script",
                               collie::AssetPointer(session.engine().assets().loadUntyped({{}, script}, "Script",
                                                                                          "the editor")));
                }
            }
            if (!session.notices().check(edit.commit())) {
                return;
            }
            std::string also;
            for (const auto& [name, count] : countOf()) {
                const auto old = before.find(name);
                if (name != chosen && count > (old == before.end() ? 0 : old->second)) {
                    also += (also.empty() ? "" : ", ") + collie::labelFor(name);
                }
            }
            if (!also.empty()) {
                session.notices().inform(
                    std::format("Also added {}, because {} needs it.", also, collie::labelFor(chosen)));
            }
        });
    }
    ImGui::EndPopup();
}

void InspectorPanel::drawMaterial(Session& session, const std::string& path) {
    auto form = readMaterial(session.document(), path);
    if (!form) {
        ImGui::PushTextWrapPos();
        ImGui::TextColored(Colors::error, "%s", form.error().text().c_str());
        ImGui::PopTextWrapPos();
        return;
    }
    if (const collie::Object* changed = session.changedData(path)) {
        form->data = *changed;
    }
    if (controls_.drawData(session, form->type, form->data)) {
        session.changeData(path, std::move(form->data), [&session, path](const collie::Object& finished) {
            return changeMaterial(session.document(), path, finished);
        });
    }
    if (!form->hasInputs) {
        ImGui::PushTextWrapPos();
        ImGui::TextColored(Colors::error, "The shader could not be loaded. The Log says why.");
        ImGui::PopTextWrapPos();
    }
}

void InspectorPanel::drawAssets(Session& session, const TextureLookup& textures, AssetPreview& preview) {
    if (session.selectedAssets.size() > 1) {
        ImGui::TextDisabled("%d files", static_cast<int>(session.selectedAssets.size()));
        return;
    }
    const std::string path = session.selectedAssets.front();
    labrador::AssetManager& assets = session.engine().assets();
    const std::string type = assets.typeOf(path);
    ImGui::PushID(path.c_str());
    boldText(nameOf(path));
    ImGui::TextDisabled("%s", type.empty() ? "Folder" : collie::labelFor(type).c_str());
    ImGui::PushTextWrapPos();
    ImGui::TextDisabled("%s", path.c_str());
    ImGui::PopTextWrapPos();
    if (type == dalmatian::Texture::assetTypeName) {
        const auto texture = assets.load<dalmatian::Texture>(path, "the editor");
        if (texture.slot() && texture.slot()->isLoaded()) {
            ImGui::Text("%d x %d pixels", texture->size().width, texture->size().height);
            const float width = ImGui::GetContentRegionAvail().x;
            drawTexture(textures, texture, {width, std::min(width, ImGui::GetFontSize() * 16.0f)});
        } else {
            ImGui::TextColored(Colors::error, "This file could not be loaded.");
        }
    }
    if (type == basset::AudioClip::assetTypeName) {
        preview.drawSound(session, path);
    } else if (type == dalmatian::Font::assetTypeName) {
        preview.drawFont(session, textures, path);
    } else if (type == dalmatian::MaterialAsset::assetTypeName) {
        drawMaterial(session, path);
    }
    const labrador::AssetEntry* entry = assets.index().find(path);
    const collie::TypeInfo* settings = session.engine().registry().findByName(assets.settingsTypeOf(path));
    if (entry && settings) {
        ImGui::SeparatorText("Import settings");
        const collie::Object* changed = session.changedData(path);
        collie::Object data = changed ? *changed : entry->settings;
        if (controls_.drawData(session, *settings, data)) {
            session.changeData(path, std::move(data), [&session, path](collie::Object finished) {
                return changeSettings(session.document(), path, std::move(finished));
            });
        }
    }
    ImGui::PopID();
}

void InspectorPanel::draw(Session& session, const TextureLookup& textures, AssetPreview& preview) {
    controls_.setTextures(&textures);
    if (ImGui::Begin("Inspector")) {
        const std::vector<Id64> objects = session.selection.existing(session.objects());
        if (objects.empty() && !session.selectedAssets.empty()) {
            drawAssets(session, textures, preview);
        } else if (objects.empty()) {
            ImGui::TextDisabled("Nothing is selected.");
        } else {
            // Another selection has other controls, so that one that is still active cannot change the wrong objects.
            ImGui::PushID(objects.back().toString().c_str());
            ImGui::PushID(static_cast<int>(objects.size()));
            drawObjects(session, objects);
            int number = 0;
            for (const ComponentGroup& group : commonComponents(session.objects(), objects)) {
                ImGui::PushID(number++);
                drawComponent(session, group);
                ImGui::PopID();
            }
            if (!session.game()) {
                drawAddComponent(session, objects);
            }
            ImGui::PopID();
            ImGui::PopID();
        }
    }
    ImGui::End();
    controls_.setTextures(nullptr);
}

}  // namespace mutt::shepherd::ui
