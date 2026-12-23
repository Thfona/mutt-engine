#pragma once

#include <optional>
#include <string>

#include "session.h"

namespace mutt::shepherd::ui {

// The list of recent projects, and the dialogs to create or open one. See docs/specs/shepherd.md §2.1.
class StartScreen {
public:
    StartScreen(newfoundland::Platform& platform, newfoundland::WindowId window, Notices& notices)
        : platform_(platform), window_(window), notices_(notices) {}

    // Fills the window. Returns the folder of the project to open.
    std::optional<std::string> draw(RecentProjects& recent);
    // These also work while a project is open.
    void askToCreate() { opening_ = "New project"; }
    void askToOpen() { opening_ = "Open project"; }
    std::optional<std::string> drawDialogs();
    void folderChosen(const newfoundland::FolderChosenEvent& event);

private:
    void folderField();

    newfoundland::Platform& platform_;
    newfoundland::WindowId window_;
    Notices& notices_;
    const char* opening_ = nullptr;
    std::string name_ = "My Game";
    std::string folder_;
    std::string problem_;
    bool creating_ = false;
};

}  // namespace mutt::shepherd::ui
