#include <algorithm>
#include <format>
#include <utility>

#include "mutt/collie/registry.h"
#include "mutt/engine/engine.h"
#include "mutt/labrador/asset_manager.h"
#include "mutt/shepherd/asset_commands.h"
#include "panels.h"

namespace mutt::shepherd::ui {
namespace {

constexpr const char* root = "res://";
constexpr const char* nameTitle = "Name of the file";
constexpr const char* deleteTitle = "Delete files";
constexpr const char* usesTitle = "Uses";
constexpr const char* mapTitle = "Import Tiled map";

std::string inside(const std::string& path) { return path.substr(std::string_view(root).size()); }

// The folders directly in a folder, as complete paths.
std::vector<std::string> foldersIn(Session& session, const std::string& folder) {
    std::vector<std::string> result;
    const std::string prefix = folder == root ? std::string() : inside(folder) + "/";
    const auto& folders = session.engine().assets().listing().folders;
    for (auto it = folders.lower_bound(prefix); it != folders.end() && it->starts_with(prefix); ++it) {
        if (it->size() > prefix.size() && it->find('/', prefix.size()) == std::string::npos) {
            result.push_back(root + *it);
        }
    }
    return result;
}

// What findUses returned, for people.
std::string userName(const std::string& user) {
    return user.empty() ? "The open scene" : user == "res://project.mutt" ? "Project settings" : user;
}

// Draws text in the middle of a width, and cuts off what does not fit.
void centeredText(ImDrawList& list, ImVec2 position, float width, const std::string& text) {
    const float full = ImGui::CalcTextSize(text.c_str()).x;
    const float start = position.x + std::max(0.0f, (width - full) * 0.5f);
    list.PushClipRect(position, {position.x + width, position.y + ImGui::GetTextLineHeight()}, true);
    list.AddText({start, position.y}, ImGui::GetColorU32(ImGuiCol_Text), text.c_str());
    list.PopClipRect();
}

}  // namespace

// --- Commands ---

void AssetsPanel::show(Session& session, const std::string& path) {
    search_.clear();
    folder_ = folderOf(path);
    scrollTo_ = path;
    session.selectAssets({path});
}

void AssetsPanel::moveTo(Session& session, const std::string& folder) {
    session.later([&session, folder, paths = draggedPaths(ImGui::GetDragDropPayload())] {
        session.afterMove(moveAssets(session.document(), paths, folder));
    });
}

void AssetsPanel::import(Session& session, const std::vector<std::string>& files) {
    session.finishChange();
    const auto imported = importFiles(session.document(), files, folder_);
    if (!imported) {
        session.notices().warn(imported.error().text());
        return;
    }
    if (!imported->paths.empty()) {
        show(session, imported->paths.front());
        session.selectAssets(imported->paths);
    }
    if (!imported->skipped.empty()) {
        std::string names;
        for (const std::string& name : imported->skipped) {
            names += "\n" + name;
        }
        session.notices().warn("The engine cannot use these files, so they were not imported:" + names);
    }
}

// What a new file is made of. nullptr if it needs nothing.
const char* AssetsPanel::sourceType(Task task) {
    switch (task) {
        case Task::Tileset:
        case Task::Clip: return dalmatian::Texture::assetTypeName;
        case Task::States: return poodle::Clip::assetTypeName;
        case Task::Material: return dalmatian::Shader::assetTypeName;
        default: return nullptr;
    }
}

void AssetsPanel::ask(Session& session, Task task) {
    task_ = task;
    problem_.clear();
    image_.clear();
    const auto& selected = session.selectedAssets;
    const char* source = sourceType(task);
    if (source && selected.size() == 1 && session.engine().assets().typeOf(selected.front()) == source) {
        image_ = selected.front();
    }
    const std::string picture = nameOf(image_).substr(0, nameOf(image_).rfind('.'));
    switch (task) {
        case Task::Folder: name_ = "folder"; break;
        case Task::Scene: name_ = "scene"; break;
        case Task::Script: name_ = "script"; break;
        case Task::Tileset: name_ = image_.empty() ? "tiles" : picture; break;
        case Task::Clip: name_ = image_.empty() ? "clip" : picture; break;
        case Task::States: name_ = image_.empty() ? "states" : picture; break;
        case Task::Shader: name_ = "shader"; break;
        case Task::Effect: name_ = "effect"; break;
        case Task::Strings: name_ = "en"; break;
        case Task::Material: name_ = image_.empty() ? "material" : picture; break;
        case Task::Rename: name_ = selected.empty() ? "" : nameOf(selected.front()); break;
    }
    opening_ = nameTitle;
}

void AssetsPanel::askToRename(Session& session) {
    if (session.selectedAssets.size() == 1) {
        ask(session, Task::Rename);
    }
}

void AssetsPanel::askToDelete(Session& session) {
    if (!session.selectedAssets.empty()) {
        session.finishChange();
        users_ = findUses(session.document(), session.selectedAssets);
        opening_ = deleteTitle;
    }
}

Result<std::string> AssetsPanel::finishTask(Session& session) {
    Document& document = session.document();
    session.finishChange();
    switch (task_) {
        case Task::Folder: return createFolder(document, folder_, name_);
        case Task::Scene: return createScene(document, folder_, name_);
        case Task::Script: return createScript(document, folder_, name_);
        case Task::Tileset: return createTileset(document, folder_, name_, image_, {size_[0], size_[1]});
        case Task::Clip: return createClip(document, folder_, name_, image_, {size_[0], size_[1]});
        case Task::States: return createStates(document, folder_, name_, image_);
        case Task::Shader: return createShader(document, folder_, name_, dalmatian::ShaderKind::Sprite);
        case Task::Effect: return createShader(document, folder_, name_, dalmatian::ShaderKind::Screen);
        case Task::Strings: return createStrings(document, folder_, name_);
        case Task::Material: return createMaterial(document, folder_, name_, image_);
        case Task::Rename: break;
    }
    if (session.selectedAssets.empty()) {
        return Error(ErrorCode::NotFound, "the file is gone");
    }
    const std::string old = session.selectedAssets.front();
    const auto scripts = renameAsset(document, old, name_);
    if (!scripts) {
        return scripts.error();
    }
    session.afterMove(scripts);
    const Command* done = document.history().nextUndo();
    const bool moved = done && !done->moves.empty() && done->moves.front().from == inside(old);
    return moved ? root + done->moves.front().to : old;
}

// --- Menus ---

void AssetsPanel::createMenu(Session& session) {
    const std::pair<const char*, Task> items[] = {{"Folder", Task::Folder},
                                                  {"Scene", Task::Scene},
                                                  {"Script", Task::Script},
                                                  {"Tileset", Task::Tileset},
                                                  {"Animation clip", Task::Clip},
                                                  {"Animation states", Task::States},
                                                  {"String table", Task::Strings},
                                                  {"Material", Task::Material},
                                                  {"Shader for sprites", Task::Shader},
                                                  {"Shader for full-screen effects", Task::Effect}};
    for (const auto& [label, task] : items) {
        if (ImGui::MenuItem(label)) {
            ask(session, task);
        }
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Import Tiled map...")) {
        mapPrefab_.clear();
        mapFolder_ = folder_;
        mapPlan_.reset();
        problem_.clear();
        opening_ = mapTitle;
    }
}

void AssetsPanel::fileMenu(Session& session, const std::string& path) {
    const std::string type = session.engine().assets().typeOf(path);
    if (ImGui::MenuItem(type == basset::AudioClip::assetTypeName ? "Play" : "Open")) {
        open(session, path);
    }
    if (!mapOfPrefab(session.document(), path).empty() && ImGui::MenuItem("Import again")) {
        session.later([this, &session, path] { importMapAgain(session, path); });
    }
    if (ImGui::MenuItem("Rename...", "F2", false, session.selectedAssets.size() == 1)) {
        askToRename(session);
    }
    if (ImGui::MenuItem("Find uses")) {
        session.finishChange();
        users_ = findUses(session.document(), session.selectedAssets);
        opening_ = usesTitle;
    }
    if (ImGui::MenuItem("Copy path")) {
        session.notices().check(session.platform().setClipboardText(path));
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Delete...", "Delete")) {
        askToDelete(session);
    }
}

void AssetsPanel::open(Session& session, const std::string& path) {
    if (session.engine().assets().listing().folders.contains(inside(path))) {
        folder_ = path;
        search_.clear();
    } else {
        session.opening = Session::OpenRequest{path};
    }
}

// --- Folders ---

void AssetsPanel::acceptMove(Session& session, const std::string& folder) {
    if (ImGui::BeginDragDropTarget()) {
        if (ImGui::AcceptDragDropPayload(draggedAssets)) {
            moveTo(session, folder);
        }
        acceptObjects(session, folder);
        ImGui::EndDragDropTarget();
    }
}

void AssetsPanel::acceptObjects(Session& session, const std::string& folder) {
    if (session.game()) {
        return;
    }
    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(draggedObjects)) {
        session.createPrefabs(draggedIds(*payload), folder);
    }
}

void AssetsPanel::folderRow(Session& session, const std::string& folder) {
    const std::vector<std::string> children = foldersIn(session, folder);
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick |
                               ImGuiTreeNodeFlags_SpanAvailWidth;
    flags |= children.empty() ? ImGuiTreeNodeFlags_Leaf : ImGuiTreeNodeFlags_None;
    flags |= folder == root ? ImGuiTreeNodeFlags_DefaultOpen : ImGuiTreeNodeFlags_None;
    flags |= folder == folder_ ? ImGuiTreeNodeFlags_Selected : ImGuiTreeNodeFlags_None;
    if (folder != folder_ && isIn(folder_, folder) && folder_ != lastFolder_) {
        ImGui::SetNextItemOpen(true);
    }
    const bool unfolded = ImGui::TreeNodeEx(folder.c_str(), flags, "%s",
                                        folder == root ? "Project" : nameOf(folder).c_str());
    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
        folder_ = folder;
        search_.clear();
    }
    acceptMove(session, folder);
    if (unfolded) {
        for (const std::string& child : children) {
            folderRow(session, child);
        }
        ImGui::TreePop();
    }
}

// --- Files ---

void AssetsPanel::select(Session& session, const std::string& path, const std::vector<std::string>& shown) {
    std::vector<std::string> selected = session.selectedAssets;
    const ImGuiIO& io = ImGui::GetIO();
    const auto from = std::ranges::find(shown, anchor_);
    const auto to = std::ranges::find(shown, path);
    if (io.KeyShift && from != shown.end() && to != shown.end()) {
        session.selectAssets({std::min(from, to), std::max(from, to) + 1});
        return;
    }
    anchor_ = path;
    if (!io.KeyCtrl) {
        selected = {path};
    } else if (std::erase(selected, path) == 0) {
        selected.push_back(path);
    }
    session.selectAssets(std::move(selected));
}

void AssetsPanel::picture(Session& session, const TextureLookup& textures, const std::string& path, ImVec2 low,
                          float side) {
    labrador::AssetManager& assets = session.engine().assets();
    const std::string type = assets.typeOf(path);
    ImDrawList& list = *ImGui::GetWindowDrawList();
    const ImVec2 center{low.x + side * 0.5f, low.y + side * 0.5f};
    if (type == "Texture") {
        auto preview = previews_.find(path);
        // A few in each frame, so that a folder full of images does not stop the editor.
        if (preview == previews_.end() && loading_ > 0) {
            --loading_;
            preview = previews_.emplace(path, assets.load<dalmatian::Texture>(path, "the editor")).first;
        }
        if (preview != previews_.end()) {
            seen_.insert(path);
            const labrador::AssetRef<dalmatian::Texture>& texture = preview->second;
            if (texture.slot() && texture.slot()->isLoaded()) {
                const float width = static_cast<float>(texture->size().width);
                const float height = static_cast<float>(texture->size().height);
                const float scale = side / std::max({width, height, 1.0f});
                const ImVec2 before = ImGui::GetCursorScreenPos();
                ImGui::SetCursorScreenPos({center.x - width * scale * 0.5f, center.y - height * scale * 0.5f});
                drawTexture(textures, texture, {side, side});
                ImGui::SetCursorScreenPos(before);
                return;
            }
            drawGlyph(list, Glyph::File, center, side * 0.35f, ImGui::GetColorU32(Colors::error));
            return;
        }
    }
    const Glyph glyph = type.empty() ? Glyph::Folder : isCode(type) ? Glyph::Script : Glyph::File;
    const ImU32 color = ImGui::GetColorU32(type.empty() ? ImVec4{0.85f, 0.7f, 0.4f, 1.0f}
                                                        : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    drawGlyph(list, glyph, center, side * 0.35f, color);
}

void AssetsPanel::files(Session& session, const TextureLookup& textures) {
    std::vector<std::string> shown;
    const auto& entries = session.engine().assets().index().entries();
    if (search_.empty()) {
        shown = foldersIn(session, folder_);
        const std::string prefix = folder_ == root ? std::string(root) : folder_ + "/";
        for (auto it = entries.lower_bound(prefix); it != entries.end() && it->first.starts_with(prefix); ++it) {
            if (it->first.find('/', prefix.size()) == std::string::npos) {
                shown.push_back(it->first);
            }
        }
    } else {
        for (const auto& [path, entry] : entries) {
            if (matchesSearch(nameOf(path), search_)) {
                shown.push_back(path);
            }
        }
    }
    if (shown.empty()) {
        ImGui::TextDisabled(search_.empty() ? "This folder is empty. Drop files on the window to import them."
                                            : "Nothing matches the search.");
    }

    const float side = ImGui::GetFontSize() * 4.5f;
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const ImVec2 cell{side + 2.0f * gap, side + ImGui::GetTextLineHeight() + gap * 1.5f};
    const int columns = std::max(1, static_cast<int>((ImGui::GetContentRegionAvail().x + gap) / (cell.x + gap)));
    const int count = static_cast<int>(shown.size());
    ImGuiListClipper clipper;
    clipper.Begin((count + columns - 1) / columns, cell.y + ImGui::GetStyle().ItemSpacing.y);
    if (const auto target = std::ranges::find(shown, scrollTo_); target != shown.end()) {
        clipper.IncludeItemByIndex(static_cast<int>(target - shown.begin()) / columns);
    }
    while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            for (int i = row * columns; i < std::min((row + 1) * columns, count); ++i) {
                const std::string& path = shown[static_cast<std::size_t>(i)];
                if (i % columns != 0) {
                    ImGui::SameLine(0.0f, gap);
                }
                file(session, textures, path, shown, cell, side);
            }
        }
    }
    if (!scrollTo_.empty() && std::ranges::find(shown, scrollTo_) == shown.end()) {
        scrollTo_.clear();
    }
    if (search_.empty() && ImGui::BeginDragDropTargetCustom(ImGui::GetCurrentWindow()->InnerRect,
                                                            ImGui::GetID("New prefab"))) {
        acceptObjects(session, folder_);
        ImGui::EndDragDropTarget();
    }
    // The empty space stands for the folder.
    if (ImGui::IsWindowHovered() && !ImGui::IsAnyItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        session.selectedAssets.clear();
    }
    if (ImGui::BeginPopupContextWindow("Folder menu",
                                       ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems)) {
        createMenu(session);
        ImGui::EndPopup();
    }
}

void AssetsPanel::file(Session& session, const TextureLookup& textures, const std::string& path,
                       const std::vector<std::string>& shown, ImVec2 cell, float side) {
    const auto isSelected = [&] {
        return std::ranges::find(session.selectedAssets, path) != session.selectedAssets.end();
    };
    ImGui::PushID(path.c_str());
    const ImVec2 low = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(nameOf(path).c_str(), cell);
    const bool hovered = ImGui::IsItemHovered();
    if (path == scrollTo_) {
        ImGui::SetScrollHereY();
        scrollTo_.clear();
    }
    if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        open(session, path);
    } else if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
        // Several files stay selected until it is clear that they are not being dragged.
        pressed_ = isSelected() && !ImGui::GetIO().KeyCtrl && !ImGui::GetIO().KeyShift ? path : std::string();
        if (pressed_.empty()) {
            select(session, path, shown);
        }
    } else if (ImGui::IsItemDeactivated() && hovered && pressed_ == path) {
        select(session, path, shown);
    }
    if (ImGui::BeginDragDropSource()) {
        pressed_.clear();
        dragPaths(isSelected() ? session.selectedAssets : std::vector<std::string>{path});
        const std::size_t number = isSelected() ? session.selectedAssets.size() : 1;
        ImGui::TextUnformatted(number == 1 ? nameOf(path).c_str() : std::format("{} files", number).c_str());
        ImGui::EndDragDropSource();
    }
    if (session.engine().assets().listing().folders.contains(inside(path))) {
        acceptMove(session, path);
    }
    if (ImGui::BeginPopupContextItem("File menu")) {
        if (ImGui::IsWindowAppearing() && !isSelected()) {
            session.selectAssets({path});
            anchor_ = path;
        }
        fileMenu(session, path);
        ImGui::EndPopup();
    } else if (hovered && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        ImGui::SetItemTooltip("%s", path.c_str());
    }

    ImDrawList& list = *ImGui::GetWindowDrawList();
    if (hovered || isSelected()) {
        list.AddRectFilled(low, {low.x + cell.x, low.y + cell.y},
                           ImGui::GetColorU32(isSelected() ? ImGuiCol_Header : ImGuiCol_FrameBgHovered),
                           ImGui::GetStyle().FrameRounding);
    }
    const float edge = (cell.x - side) * 0.5f;
    picture(session, textures, path, {low.x + edge, low.y + edge * 0.5f}, side);
    centeredText(list, {low.x + edge * 0.5f, low.y + side + edge}, cell.x - edge, nameOf(path));
    // Only the cell counts for the layout, and not the picture in it.
    ImGui::SetCursorScreenPos(low);
    ImGui::Dummy(cell);
    ImGui::PopID();
}

// --- Dialogs ---

void AssetsPanel::nameDialog(Session& session) {
    if (!beginDialog(nameTitle)) {
        return;
    }
    const bool cuts = task_ == Task::Tileset || task_ == Task::Clip;
    const char* source = sourceType(task_);
    const float width = ImGui::GetFontSize() * 22.0f;
    ImGui::TextUnformatted(task_ == Task::Rename ? "New name" : "Name");
    if (ImGui::IsWindowAppearing()) {
        ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth(width);
    const bool entered = ImGui::InputText("##name", &name_,
                                          ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
    if (source) {
        ImGui::TextUnformatted(cuts ? "Image" : task_ == Task::States ? "Clip of the first state" : "Shader");
        ImGui::SetNextItemWidth(width);
        if (beginCombo("##image", image_.empty() ? "None" : image_.c_str(), ImGuiComboFlags_HeightLarge)) {
            searchBox(imageSearch_);
            for (const labrador::AssetEntry* entry : session.engine().assets().entriesOfType(source)) {
                if (matchesSearch(entry->path, imageSearch_) &&
                    ImGui::Selectable(entry->path.c_str(), entry->path == image_)) {
                    image_ = entry->path;
                }
            }
            ImGui::EndCombo();
        }
    }
    if (cuts) {
        ImGui::TextUnformatted(task_ == Task::Tileset ? "Size of a tile, in pixels" : "Size of a frame, in pixels");
        ImGui::SetNextItemWidth(width);
        ImGui::InputInt2("##size", size_);
    }
    if (!problem_.empty()) {
        ImGui::PushTextWrapPos(width);
        ImGui::TextColored(Colors::error, "%s", problem_.c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::Separator();
    if (dialogButton(task_ == Task::Rename ? "Rename" : "Create") || entered) {
        if (const auto path = finishTask(session)) {
            show(session, *path);
            ImGui::CloseCurrentPopup();
        } else {
            problem_ = path.error().text();
        }
    }
    if (dialogButton("Cancel") || escape()) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void AssetsPanel::userList(Session& session) {
    ImGui::BeginChild("Users", {ImGui::GetFontSize() * 28.0f, ImGui::GetFontSize() * 8.0f}, ImGuiChildFlags_Borders);
    for (const std::string& user : users_) {
        if (ImGui::Selectable(userName(user).c_str(), false, ImGuiSelectableFlags_NoAutoClosePopups) &&
            session.engine().assets().index().find(user)) {
            session.revealing = user;
            leaveUsers_ = true;
        }
    }
    ImGui::EndChild();
}

void AssetsPanel::deleteDialog(Session& session) {
    if (!beginDialog(deleteTitle)) {
        return;
    }
    const std::vector<std::string>& selected = session.selectedAssets;
    const std::string what = selected.size() == 1 ? nameOf(selected.front()) : std::format("{} files", selected.size());
    dialogText(std::format("Delete {}? Undo brings it back. After 30 days, it is gone for good.", what));
    if (users_.empty()) {
        dialogText("Nothing in the project uses it.");
    } else {
        ImGui::TextColored(Colors::warning, "It is still used by:");
        userList(session);
    }
    ImGui::Separator();
    if (dialogButton("Delete")) {
        session.later([&session, selected] { session.notices().check(deleteAssets(session.document(), selected)); });
        ImGui::CloseCurrentPopup();
    }
    if (dialogButton("Cancel") || escape() || std::exchange(leaveUsers_, false)) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void AssetsPanel::usesDialog(Session& session) {
    if (!beginDialog(usesTitle)) {
        return;
    }
    if (users_.empty()) {
        dialogText("No scene, asset, or script refers to it. Scripts that put a path together from parts are not found.");
    } else {
        dialogText("It is used by:");
        userList(session);
    }
    if (dialogButton("Close") || escape() || std::exchange(leaveUsers_, false)) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

// --- Maps of Tiled ---

void AssetsPanel::fileChosen(const newfoundland::FileChosenEvent& event) {
    if (!event.error.empty()) {
        problem_ = event.error + ". Type the path of the map instead.";
    } else if (event.path) {
        problem_.clear();
        map_ = *event.path;
    }
}

void AssetsPanel::importMapAgain(Session& session, const std::string& prefab) {
    map_ = mapOfPrefab(session.document(), prefab);
    mapPrefab_ = prefab;
    mapPlan_.reset();
    if (!importMap(session)) {
        opening_ = mapTitle;
    }
}

bool AssetsPanel::importMap(Session& session) {
    session.finishChange();
    problem_.clear();
    if (map_.empty()) {
        problem_ = "Choose a map first.";
        return false;
    }
    auto plan = planTiledImport(session.document(), map_,
                                mapPrefab_.empty() ? prefabForMap(map_, mapFolder_) : mapPrefab_);
    if (!plan) {
        problem_ = plan.error().text();
        return false;
    }
    if (!plan->changed.empty()) {
        mapPlan_ = std::move(plan).value();
        return false;
    }
    finishMap(session, *plan);
    return true;
}

void AssetsPanel::finishMap(Session& session, const TiledPlan& plan) {
    if (!session.notices().check(importTiledMap(session.document(), plan))) {
        return;
    }
    if (!plan.warning.empty()) {
        session.notices().warn(plan.warning);
    }
    show(session, plan.prefab);
}

void AssetsPanel::mapDialog(Session& session) {
    if (!beginDialog(mapTitle)) {
        return;
    }
    const float unit = ImGui::GetFontSize();
    if (mapPlan_) {
        dialogText("The import replaces these files, which this map did not make, or which were changed since then:");
        ImGui::BeginChild("Changed", {unit * 28.0f, unit * 8.0f}, ImGuiChildFlags_Borders);
        for (const std::string& path : mapPlan_->changed) {
            ImGui::TextUnformatted(path.c_str());
        }
        ImGui::EndChild();
        ImGui::Separator();
        if (dialogButton("Replace")) {
            session.later([this, &session, plan = *mapPlan_] { finishMap(session, plan); });
            ImGui::CloseCurrentPopup();
        }
    } else {
        ImGui::TextUnformatted("Map, a .tmj file");
        ImGui::SetNextItemWidth(unit * 28.0f);
        ImGui::InputText("##map", &map_);
        ImGui::SameLine();
        if (ImGui::Button("Choose...")) {
            session.platform().openFileDialog(newfoundland::WindowId::None,
                                              map_.empty() ? session.engine().project().folder : folderOf(map_),
                                              "Tiled map", {"tmj", "json"});
        }
        if (mapPrefab_.empty()) {
            ImGui::TextUnformatted("Folder in the project");
            ImGui::SetNextItemWidth(unit * 28.0f);
            if (beginCombo("##map folder", mapFolder_.c_str(), ImGuiComboFlags_HeightLarge)) {
                if (ImGui::Selectable(root, mapFolder_ == root)) {
                    mapFolder_ = root;
                }
                for (const std::string& folder : session.engine().assets().listing().folders) {
                    if (ImGui::Selectable((root + folder).c_str(), mapFolder_ == root + folder)) {
                        mapFolder_ = root + folder;
                    }
                }
                ImGui::EndCombo();
            }
        }
        if (!problem_.empty()) {
            ImGui::PushTextWrapPos(unit * 34.0f);
            ImGui::TextColored(Colors::error, "%s", problem_.c_str());
            ImGui::PopTextWrapPos();
        }
        ImGui::Separator();
        if (dialogButton("Import") && importMap(session)) {
            ImGui::CloseCurrentPopup();
        }
    }
    if (dialogButton("Cancel") || escape()) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

// --- Panel ---

void AssetsPanel::draw(Session& session, const TextureLookup& textures) {
    if (!session.revealing.empty()) {
        show(session, std::exchange(session.revealing, {}));
    }
    const auto& folders = session.engine().assets().listing().folders;
    while (folder_ != root && !folders.contains(inside(folder_))) {
        folder_ = folderOf(folder_);
    }
    loading_ = 3;
    seen_.clear();
    if (ImGui::Begin("Assets")) {
        ImGui::BeginChild("Folders", {ImGui::GetFontSize() * 12.0f, 0},
                          ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);
        const std::string before = folder_;
        folderRow(session, root);
        lastFolder_ = before;
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginGroup();
        if (ImGui::Button("+")) {
            ImGui::OpenPopup("Create");
        }
        ImGui::SetItemTooltip("Create a file or folder");
        if (ImGui::BeginPopup("Create")) {
            createMenu(session);
            ImGui::EndPopup();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
        ImGui::InputTextWithHint("##search", "Search in all folders", &search_);
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", search_.empty() ? folder_.c_str() : "All folders");
        ImGui::BeginChild("Files", {0, 0}, ImGuiChildFlags_Borders);
        files(session, textures);
        ImGui::EndChild();
        ImGui::EndGroup();
    }
    ImGui::End();
    // Pictures that are not shown any more are kept for a while, but not without a limit.
    if (previews_.size() > 256) {
        std::erase_if(previews_, [&](const auto& preview) { return !seen_.contains(preview.first); });
    }
    if (opening_) {
        ImGui::OpenPopup(std::exchange(opening_, nullptr));
    }
    nameDialog(session);
    deleteDialog(session);
    usesDialog(session);
    mapDialog(session);
}

}  // namespace mutt::shepherd::ui
