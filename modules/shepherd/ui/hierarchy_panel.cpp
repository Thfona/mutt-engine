#include <algorithm>
#include <cstring>

#include "imgui_internal.h"
#include "mutt/shepherd/asset_commands.h"
#include "mutt/shepherd/object_commands.h"
#include "panels.h"

namespace mutt::shepherd::ui {

using corgi::GameObject;

bool HierarchyPanel::matches(const GameObject& object) {
    bool any = matchesSearch(object.name(), search_);
    for (const auto& child : object.children()) {
        any = matches(*child) || any;
    }
    if (any) {
        shown_.insert(object.fileId());
    }
    return any;
}

void HierarchyPanel::createMenu(Session& session, Id64 parent) {
    struct Entry {
        const char* label;
        const char* component;
    };
    for (const Entry& entry : {Entry{"Empty object", nullptr}, Entry{"Sprite", "SpriteRenderer"},
                               Entry{"Tilemap", "Tilemap"}, Entry{"Camera", "Camera"}}) {
        if (ImGui::MenuItem(entry.label)) {
            std::vector<std::string_view> components;
            if (entry.component) {
                components.emplace_back(entry.component);
            }
            session.later([&session, name = entry.component ? entry.label : "Object", parent, components] {
                session.createObject(name, parent, components);
            });
        }
    }
}

void HierarchyPanel::drop(Session& session, Id64 parent, int index, const ImGuiPayload& payload) {
    const auto keep = ImGui::GetIO().KeyAlt ? corgi::Keep::Local : corgi::Keep::World;
    session.later([&session, parent, index, keep, ids = draggedIds(payload)] {
        session.notices().check(moveObjects(session.document(), ids, parent, index, keep));
    });
}

void HierarchyPanel::dropAssets(Session& session, Id64 parent) {
    const std::vector<std::string> paths = draggedPaths(ImGui::GetDragDropPayload());
    const bool any = std::ranges::any_of(
        paths, [&](const std::string& path) { return canBePlaced(session.document(), path); });
    if (any && ImGui::AcceptDragDropPayload(draggedAssets)) {
        const GameObject* object = session.document().find(parent);
        const Vec2 position = object ? object->transform().worldPosition() : session.state.viewPosition;
        session.later([&session, paths, parent, position] {
            session.selectCreated(placeAssets(session.document(), paths, position, parent));
        });
    }
}

void HierarchyPanel::prefabMenu(Session& session, const GameObject& object) {
    const Id64 id = object.fileId();
    if (object.prefab()) {
        ImGui::Separator();
        const std::string path = prefabPathOf(object);
        if (ImGui::MenuItem("Open prefab", nullptr, false, !path.empty())) {
            session.opening = Session::OpenRequest{path};
        }
        const auto& all = session.differences(id);
        if (ImGui::MenuItem("Revert all", nullptr, false, !all.empty())) {
            session.revert(id, all);
        }
        if (ImGui::MenuItem("Apply all to prefab", nullptr, false, !all.empty())) {
            session.apply(id, all);
        }
        if (ImGui::MenuItem("Unlink prefab")) {
            session.later([&session, id] { session.notices().check(unlinkPrefab(session.document(), id)); });
        }
        return;
    }
    if (const GameObject* instance = instanceOf(session.document(), id)) {
        for (const corgi::PrefabDifference& difference : session.differences(instance->fileId())) {
            if (difference.kind == corgi::PrefabDifference::Kind::AddedObject && difference.object == id) {
                ImGui::Separator();
                applyItem(session, *instance, difference);
            }
        }
    }
}

void HierarchyPanel::click(Session& session, Id64 id) {
    const ImGuiIO& io = ImGui::GetIO();
    Selection& selection = session.selection;
    const auto from = std::ranges::find(order_, anchor_);
    const auto to = std::ranges::find(order_, id);
    if (io.KeyShift && from != order_.end() && to != order_.end()) {
        std::vector<Id64> range(std::min(from, to), std::max(from, to) + 1);
        if (from > to) {
            std::ranges::reverse(range);  // the clicked one is the most recent
        }
        selection.set(std::move(range));
        return;
    }
    if (io.KeyCtrl) {
        selection.toggle(id);
    } else {
        selection.set({id});
    }
    anchor_ = id;
}

void HierarchyPanel::row(Session& session, GameObject& object, std::size_t index) {
    const Id64 id = object.fileId();
    if (!search_.empty() && !shown_.contains(id)) {
        return;
    }
    nextOrder_.push_back(id);
    ImGui::PushID(id.toString().c_str());
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth |
                               ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_AllowOverlap;
    if (object.children().empty()) {
        flags |= ImGuiTreeNodeFlags_Leaf;
    }
    const bool selected = session.selection.contains(id);
    if (selected) {
        flags |= ImGuiTreeNodeFlags_Selected;
    }
    if (!search_.empty() || opening_.contains(id)) {
        ImGui::SetNextItemOpen(true);
    }
    const bool editing = editing_ == id;
    // The root has the full colour, and everything below it a weaker one.
    const bool playing = session.game() != nullptr;
    const GameObject* instance = playing ? nullptr : instanceOf(session.document(), id);
    ImVec4 textColor = instance ? ImGui::ColorConvertU32ToFloat4(Colors::prefab) : ImGui::GetStyleColorVec4(ImGuiCol_Text);
    textColor.w *= object.activeInHierarchy() ? (instance && instance != &object ? 0.75f : 1.0f) : 0.45f;
    ImGui::PushStyleColor(ImGuiCol_Text, instance || object.activeInHierarchy()
                                             ? textColor : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    const std::string label = (editing ? std::string() : object.name()) + "###object";
    const float textStart = ImGui::GetCursorScreenPos().x + ImGui::GetTreeNodeToLabelSpacing();
    const bool open = ImGui::TreeNodeEx(label.c_str(), flags);
    ImGui::PopStyleColor();
    const ImRect area(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    const bool visible = ImGui::IsItemVisible();
    if (selected && scroll_ && !session.selection.empty() && session.selection.ids().back() == id) {
        if (!visible) {
            ImGui::SetScrollHereY();
        }
        scroll_ = false;
    }

    // A click on one of several selected objects keeps the others until the button is released, because it may be the
    // start of a drag.
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen()) {
        const bool plain = !ImGui::GetIO().KeyCtrl && !ImGui::GetIO().KeyShift;
        pressed_ = selected && plain ? id : Id64{};
        if (!selected || !plain) {
            click(session, id);
        }
    } else if (pressed_ == id && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        if (ImGui::IsItemHovered() && !ImGui::GetDragDropPayload()) {
            click(session, id);
        }
        pressed_ = {};
    }
    // The running game is only looked at here.
    if (!playing && ImGui::BeginPopupContextItem()) {
        if (ImGui::IsWindowAppearing() && !selected) {
            session.selection.set({id});
        }
        if (ImGui::BeginMenu("Create child")) {
            createMenu(session, id);
            ImGui::EndMenu();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Rename", "F2")) {
            session.renaming = id;
        }
        if (ImGui::MenuItem("Duplicate", "Ctrl+D")) {
            session.later([&session] { session.duplicateSelection(); });
        }
        if (ImGui::MenuItem("Cut", "Ctrl+X")) {
            session.later([&session] { session.cutSelection(); });
        }
        if (ImGui::MenuItem("Copy", "Ctrl+C")) {
            session.copySelection();
        }
        if (ImGui::MenuItem("Paste", "Ctrl+V")) {
            session.later([&session] { session.paste(); });
        }
        if (ImGui::MenuItem("Delete", "Delete")) {
            session.later([&session] { session.deleteSelection(); });
        }
        prefabMenu(session, object);
        ImGui::EndPopup();
    }
    if (!editing && ImGui::BeginDragDropSource()) {
        if (!session.selection.contains(id)) {
            session.selection.set({id});
        }
        const std::vector<Id64> dragged = topmost(session.objects(), session.selection.ids());
        ImGui::SetDragDropPayload(draggedObjects, dragged.data(), dragged.size() * sizeof(Id64));
        if (dragged.size() == 1) {
            ImGui::TextUnformatted(object.name().c_str());
        } else {
            ImGui::Text("%d objects", static_cast<int>(dragged.size()));
        }
        ImGui::EndDragDropSource();
    }
    if (!playing && ImGui::BeginDragDropTarget()) {
        constexpr auto peek = ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect;
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(draggedObjects, peek)) {
            // The edges of a row mean the place before or after it, and the middle means inside.
            const float part = (ImGui::GetMousePos().y - area.Min.y) / area.GetHeight();
            const bool firstChild = open && !object.children().empty();
            Id64 parent = object.parent() ? object.parent()->fileId() : Id64{};
            int place = static_cast<int>(index);
            ImDrawList& list = *ImGui::GetWindowDrawList();
            const ImU32 color = ImGui::GetColorU32(ImGuiCol_DragDropTarget);
            const float thickness = std::max(2.0f, ImGui::GetFontSize() * 0.12f);
            if (part < 0.25f) {
                list.AddLine(area.Min, {area.Max.x, area.Min.y}, color, thickness);
            } else if (part > 0.75f) {
                list.AddLine({area.Min.x + (firstChild ? ImGui::GetTreeNodeToLabelSpacing() : 0.0f), area.Max.y},
                             area.Max, color, thickness);
                parent = firstChild ? id : parent;
                place = firstChild ? 0 : place + 1;
            } else {
                list.AddRect(area.Min, area.Max, color, ImGui::GetStyle().FrameRounding, thickness);
                parent = id;
                place = -1;
            }
            if (payload->IsDelivery()) {
                drop(session, parent, place, *payload);
            }
        }
        dropAssets(session, id);
        ImGui::EndDragDropTarget();
    }

    if (editing) {
        ImGui::SameLine(0.0f, 0.0f);
        ImGui::SetCursorScreenPos({textStart, area.Min.y});
        ImGui::SetNextItemWidth(area.Max.x - textStart);
        if (ImGui::IsWindowAppearing() || renameStarted_) {
            ImGui::SetKeyboardFocusHere();
            renameStarted_ = false;
        }
        ImGui::InputText("##name", &name_, ImGuiInputTextFlags_AutoSelectAll);
        if (ImGui::IsItemDeactivated()) {
            if (!ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !name_.empty() && name_ != object.name()) {
                session.change("Rename " + object.name(),
                               [&](CommandScope& edit) { edit.object(id).set("name", name_); });
            }
            editing_ = {};
        }
    } else if (visible) {
        if (const std::string problem = problemOf(object); !problem.empty()) {
            ImGui::SameLine(area.Max.x - ImGui::GetWindowPos().x - ImGui::GetFontSize() * 1.4f);
            warningIcon(problem);
        }
    }
    if (open) {
        for (std::size_t i = 0; i < object.children().size(); ++i) {
            row(session, *object.children()[i], i);
        }
        ImGui::TreePop();
    }
    ImGui::PopID();
}

void HierarchyPanel::draw(Session& session) {
    const SceneObjects& objects = session.objects();
    const bool playing = session.game() != nullptr;
    if (!ImGui::Begin("Hierarchy")) {
        ImGui::End();
        return;
    }
    ImGui::BeginDisabled(playing);
    if (ImGui::Button("+")) {
        ImGui::OpenPopup("Create");
    }
    ImGui::SetItemTooltip("Create an object");
    ImGui::EndDisabled();
    if (ImGui::BeginPopup("Create")) {
        createMenu(session, {});
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##search", "Search", &search_);
    shown_.clear();
    if (!search_.empty()) {
        for (const auto& scene : objects.world().scenes()) {
            for (const auto& root : scene->roots()) {
                matches(*root);
            }
        }
    }

    // What was selected in another panel must be visible here.
    opening_.clear();
    const std::vector<Id64> selected(session.selection.ids().begin(), session.selection.ids().end());
    if (selected != lastSelection_) {
        lastSelection_ = selected;
        scroll_ = !ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);
        for (const Id64 id : selected) {
            const GameObject* object = objects.find(id);
            for (object = object ? object->parent() : nullptr; object; object = object->parent()) {
                opening_.insert(object->fileId());
            }
        }
    }
    if (const GameObject* object = objects.find(session.renaming)) {
        editing_ = session.renaming;
        name_ = object->name();
        renameStarted_ = true;
        for (object = object->parent(); object; object = object->parent()) {
            opening_.insert(object->fileId());
        }
    }
    session.renaming = {};

    ImGui::BeginChild("Tree");
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {ImGui::GetStyle().ItemSpacing.x, 0.0f});
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {ImGui::GetStyle().FramePadding.x, 2.0f});
    nextOrder_.clear();
    // While playing, every loaded scene is a group.
    const auto scenes = objects.world().scenes();
    const auto roots = objects.scene().roots();
    for (std::size_t s = 0; s < scenes.size(); ++s) {
        const std::string& path = scenes[s]->path();
        const std::string label = (path.empty() ? "Scene" : nameOf(path)) + "###scene";
        ImGui::PushID(static_cast<int>(s));
        if (scenes.size() == 1 ||
            ImGui::CollapsingHeader(label.c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_AllowOverlap)) {
            const auto inScene = scenes[s]->roots();
            for (std::size_t i = 0; i < inScene.size(); ++i) {
                row(session, *inScene[i], i);
            }
        }
        ImGui::PopID();
    }
    order_.swap(nextOrder_);
    ImGui::PopStyleVar(2);
    if (roots.empty() && scenes.size() == 1) {
        ImGui::TextDisabled("The scene is empty.");
    }

    // The empty space below the tree stands for the top level.
    const ImVec2 rest = ImGui::GetContentRegionAvail();
    ImGui::InvisibleButton("Rest", {std::max(rest.x, 1.0f), std::max(rest.y, ImGui::GetFrameHeight() * 2.0f)});
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
        session.selection.clear();
    }
    if (!playing && ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(draggedObjects)) {
            drop(session, {}, -1, *payload);
        }
        dropAssets(session, {});
        ImGui::EndDragDropTarget();
    }
    if (!playing && ImGui::BeginPopupContextItem("Rest menu")) {
        createMenu(session, {});
        ImGui::Separator();
        if (ImGui::MenuItem("Paste", "Ctrl+V")) {
            session.later([&session] { session.paste(); });
        }
        ImGui::EndPopup();
    }
    ImGui::EndChild();
    ImGui::End();
}

}  // namespace mutt::shepherd::ui
