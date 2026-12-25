#include "start_screen.h"

#include <algorithm>

#include "mutt/engine/version.h"
#include "mutt/shepherd/project_files.h"

namespace mutt::shepherd::ui {
namespace {

// Windows allows both kinds of slash, and people paste paths with quotation marks and spaces.
std::string cleanPath(std::string path) {
    std::erase(path, '"');
    while (!path.empty() && path.front() == ' ') {
        path.erase(path.begin());
    }
    while (!path.empty() && path.back() == ' ') {
        path.pop_back();
    }
#ifdef _WIN32
    std::ranges::replace(path, '\\', '/');
#endif
    while (path.size() > 1 && path.back() == '/' && path[path.size() - 2] != ':') {
        path.pop_back();
    }
    return path;
}

}  // namespace

std::optional<std::string> StartScreen::draw(RecentProjects& recent) {
    std::optional<std::string> chosen;
    std::optional<std::string> forgotten;
    const ImGuiViewport& viewport = *ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport.WorkPos);
    ImGui::SetNextWindowSize(viewport.WorkSize);
    ImGui::Begin("Start", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);
    const float unit = ImGui::GetFontSize();
    const float width = std::min(unit * 44.0f, ImGui::GetContentRegionAvail().x);
    ImGui::SetCursorPos({(ImGui::GetWindowSize().x - width) * 0.5f, unit * 3.0f});
    ImGui::BeginChild("Center", {width, 0});

    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 2.0f);
    ImGui::TextUnformatted("Mutt");
    ImGui::PopFont();
    ImGui::TextDisabled("Version %s", std::string(engineVersion()).c_str());
    ImGui::Dummy({0, unit * 0.5f});
    if (ImGui::Button("New project...", {unit * 10, unit * 2.2f})) {
        askToCreate();
    }
    ImGui::SameLine();
    if (ImGui::Button("Open project...", {unit * 10, unit * 2.2f})) {
        askToOpen();
    }
    ImGui::Dummy({0, unit});
    ImGui::SeparatorText("Recent projects");
    if (recent.list().empty()) {
        ImGui::TextDisabled("Projects that you open appear here.");
    }
    for (const RecentProject& project : recent.list()) {
        ImGui::PushID(project.folder.c_str());
        const ImVec2 at = ImGui::GetCursorScreenPos();
        if (ImGui::Selectable("##project", false, 0, {0, unit * 2.6f})) {
            chosen = project.folder;
        }
        if (ImGui::BeginPopupContextItem()) {
            if (ImGui::MenuItem("Remove from this list")) {
                forgotten = project.folder;
            }
            ImGui::EndPopup();
        }
        ImDrawList& list = *ImGui::GetWindowDrawList();
        list.AddText({at.x + unit * 0.4f, at.y + unit * 0.2f}, ImGui::GetColorU32(ImGuiCol_Text), project.name.c_str());
        list.AddText({at.x + unit * 0.4f, at.y + unit * 1.35f}, ImGui::GetColorU32(ImGuiCol_TextDisabled),
                     project.folder.c_str());
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::End();
    if (forgotten) {
        recent.remove(*forgotten);
    }
    return chosen;
}

void StartScreen::folderField() {
    const float button = ImGui::GetFontSize() * 6.0f;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 28.0f);
    ImGui::InputText("##folder", &folder_);
    ImGui::SameLine();
    if (ImGui::Button("Browse...", {button, 0})) {
        platform_.openFolderDialog(window_, cleanPath(folder_));
    }
}

void StartScreen::folderChosen(const newfoundland::FolderChosenEvent& event) {
    if (!event.error.empty()) {
        problem_ = event.error + ". Type the path of the folder instead.";
    } else if (event.path) {
        problem_.clear();
        folder_ = *event.path;
        // A new project needs an empty folder, so it goes into a new one inside a folder that is in use.
        const auto entries = platform_.files().list(folder_);
        if (creating_ && entries && !entries->empty() && !name_.empty()) {
            folder_ = newfoundland::joinPath(folder_, name_);
        }
    }
}

std::optional<std::string> StartScreen::drawDialogs() {
    std::optional<std::string> chosen;
    if (opening_) {
        creating_ = std::string_view(opening_) == "New project";
        problem_.clear();
        ImGui::OpenPopup(opening_);
        opening_ = nullptr;
    }
    const ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    const auto begin = [&](const char* name) {
        ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, {0.5f, 0.5f});
        return ImGui::BeginPopupModal(name, nullptr, ImGuiWindowFlags_AlwaysAutoResize);
    };
    const auto end = [&](const char* action, bool enabled) {
        if (!problem_.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, Colors::error);
            ImGui::PushTextWrapPos(ImGui::GetFontSize() * 33.0f);
            ImGui::TextUnformatted(problem_.c_str());
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();
        }
        ImGui::Separator();
        const bool confirmed = dialogButton(action, enabled);
        if (dialogButton("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::NewLine();
        return confirmed;
    };
    if (begin("New project")) {
        ImGui::TextUnformatted("Name");
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 28.0f);
        ImGui::InputText("##name", &name_);
        ImGui::TextUnformatted("Folder, which is created if it is missing");
        folderField();
        if (end("Create", !name_.empty() && !cleanPath(folder_).empty())) {
            const std::string folder = cleanPath(folder_);
            if (const auto created = createProject(platform_.files(), folder, name_)) {
                chosen = folder;
                ImGui::CloseCurrentPopup();
            } else {
                problem_ = created.error().text();
            }
        }
        ImGui::EndPopup();
    }
    if (begin("Open project")) {
        ImGui::TextUnformatted("Folder with the file project.mutt");
        folderField();
        if (end("Open", !cleanPath(folder_).empty())) {
            const std::string folder = cleanPath(folder_);
            if (platform_.files().isFile(newfoundland::joinPath(folder, "project.mutt"))) {
                chosen = folder;
                ImGui::CloseCurrentPopup();
            } else {
                problem_ = "There is no project.mutt in this folder.";
            }
        }
        ImGui::EndPopup();
    }
    return chosen;
}

}  // namespace mutt::shepherd::ui
