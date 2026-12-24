#pragma once

#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "editor.h"
#include "imgui_internal.h"
#include "mutt/beagle/log.h"
#include "mutt/dalmatian/image.h"
#include "sdl_gui.h"

namespace mutt::shepherd::test {

// Uses the whole editor like a person does, with a pointer and a keyboard, but without a window. Controls are found by
// their labels.
class UiDriver {
public:
    // With a GPU, picture() shows what the user would see. Otherwise nothing is drawn.
    explicit UiDriver(bool withGpu = false);
    ~UiDriver();
    UiDriver(const UiDriver&) = delete;
    UiDriver& operator=(const UiDriver&) = delete;

    // A project with a white image of one world unit, square.png. Returns its folder.
    std::string makeProject(const std::string& name = "game");
    // Starts the editor, with a project or on the start screen.
    void start(const std::string& project = {}, EditorHost host = {});
    // Ends it like closing the program.
    void stop();
    // Ends it like a crash after the last copy of unsaved work.
    void crash();
    std::string path(const std::string& name) const { return (folder_ / name).generic_string(); }

    void frames(int count = 1);
    // --- Input. Each call takes as many frames as it needs ---
    // The window is a part of its name. Fails the test if there is no such control.
    void click(std::string_view label, std::string_view window = {});
    // The last of several controls with the same label.
    void clickLast(std::string_view label, std::string_view window);
    void doubleClick(std::string_view label, std::string_view window = {});
    void rightClick(std::string_view label, std::string_view window = {});
    // Brings a panel to the front by its tab.
    void clickTab(const char* panel);
    // A tab inside a panel, which Dear ImGui does not name like other controls.
    void clickPage(std::string_view page, const char* panel);
    // Opens a page of the tab bar "Pages" inside a panel.
    void clickPage(const char* page, const char* panel);
    bool has(std::string_view label, std::string_view window = {}) const;
    ImVec2 centerOf(std::string_view label, std::string_view window = {}) const;
    // The last of several controls with the same label.
    ImVec2 lastCenterOf(std::string_view label, std::string_view window) const;
    ImRect areaOf(std::string_view label, std::string_view window = {}) const;
    // Scrolls down in a window until the control can be seen.
    void reveal(std::string_view label, const char* window);
    void moveTo(ImVec2 position);
    void button(int button, bool down);
    void clickAt(ImVec2 position);
    void drag(ImVec2 from, ImVec2 to, int button = 0);
    void wheel(float amount);
    void key(ImGuiKeyChord chord);
    void hold(ImGuiKey key, bool down);
    void type(std::string_view text);
    // Types a number into one of the fields with this label, which are counted from the top.
    void fillNumber(std::string_view label, int index, std::string_view number, std::string_view window);
    // Replaces the text of a field.
    void fill(std::string_view label, std::string_view text, std::string_view window = {});

    ui::Editor& editor() { return *editor_; }
    ui::Session& session();
    Document& document() { return session().document(); }
    corgi::GameObject& find(std::string_view name);
    newfoundland::NullPlatform& platform() { return *platform_; }
    beagle::MemorySink& log() { return *log_; }
    dalmatian::Image picture();

    // Called by Dear ImGui for every control.
    void addItem(ImGuiID id, const ImRect& area) { areas_[id] = area; }
    void nameItem(ImGuiID id, const char* label, const char* window);

private:
    struct Item {
        std::string label;
        std::string window;
        ImRect area;
    };
    const Item* item(std::string_view label, std::string_view window) const;

    std::filesystem::path folder_;
    std::shared_ptr<beagle::MemorySink> log_ = std::make_shared<beagle::MemorySink>();
    std::unique_ptr<newfoundland::NullPlatform> platform_ = newfoundland::createNullPlatform();
    std::unique_ptr<dalmatian::GpuDevice> gpu_;
    std::unique_ptr<ui::SdlGui> gui_;
    dalmatian::TextureId target_ = dalmatian::TextureId::None;
    std::unique_ptr<ui::Editor> editor_;
    std::map<ImGuiID, ImRect> areas_;
    std::vector<Item> items_;      // of the last frame
    std::vector<Item> nextItems_;
};

}  // namespace mutt::shepherd::test
