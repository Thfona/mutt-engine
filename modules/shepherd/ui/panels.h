#pragma once

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include "mutt/dalmatian/view.h"
#include "mutt/shepherd/inspection.h"
#include "mutt/shepherd/log_view.h"
#include "imgui_internal.h"
#include "mutt/shepherd/scene_queries.h"
#include "session.h"

namespace mutt::shepherd::ui {

// Finds what Dear ImGui needs to show a texture of the engine.
using TextureLookup = std::function<ImTextureID(dalmatian::TextureId)>;

// See docs/specs/shepherd.md §4.3.
class HierarchyPanel {
public:
    void draw(Session& session);

private:
    void row(Session& session, corgi::GameObject& object, std::size_t index);
    void click(Session& session, Id64 id);
    void drop(Session& session, Id64 parent, int index, const ImGuiPayload& payload);
    void createMenu(Session& session, Id64 parent);
    bool matches(const corgi::GameObject& object);

    std::string search_;
    std::unordered_set<Id64> shown_;    // while searching: matches and their ancestors
    std::vector<Id64> order_;           // the rows of the last frame
    std::vector<Id64> nextOrder_;
    std::unordered_set<Id64> opening_;  // ancestors of what was selected elsewhere
    std::vector<Id64> lastSelection_;
    Id64 pressed_;
    Id64 anchor_;
    Id64 editing_;
    std::string name_;
    bool renameStarted_ = false;
    bool scroll_ = false;
};

// See docs/specs/shepherd.md §4.4.
class InspectorPanel {
public:
    void draw(Session& session, const TextureLookup& textures);

private:
    using Values = std::vector<collie::Var>;
    using Edit = std::optional<Change>;

    void drawObjects(Session& session, const std::vector<Id64>& objects);
    void drawComponent(Session& session, const ComponentGroup& group);
    void drawProperty(Session& session, const ComponentGroup& group, const collie::Property& property);
    void drawAddComponent(Session& session, const std::vector<Id64>& objects);
    // Controls for a value, which return how to change it on every object.
    Edit control(Session& session, const collie::Property& property, const collie::PropertyType& type,
                 const Values& values);
    Edit numberControl(const char* id, const collie::Property& property, bool whole, const Values& values);
    Edit partsControl(const collie::Property& property, const Values& values);
    Edit structControl(Session& session, const collie::PropertyType& type, const Values& values);
    Edit arrayControl(Session& session, const collie::Property& property, const collie::PropertyType& type,
                      const Values& values);
    Edit assetControl(Session& session, const collie::PropertyType& type, const Values& values);
    Edit referenceControl(Session& session, const collie::PropertyType& type, const Values& values);

    const TextureLookup* textures_ = nullptr;
    ImGuiID listId_ = 0;  // the list that is being shown
    std::string search_;
};

// See docs/specs/shepherd.md §4.1 and §4.2.
class ScenePanel {
public:
    explicit ScenePanel(dalmatian::GpuDevice& gpu) : gpu_(gpu) {}
    ~ScenePanel();
    ScenePanel(const ScenePanel&) = delete;
    ScenePanel& operator=(const ScenePanel&) = delete;

    void draw(Session& session, const TextureLookup& textures);
    // Draws the scene into the texture that the panel shows. Between beginFrame and endFrame of the device only.
    Result<void> render(Session& session);

    // Between positions in the world and in the window of the program.
    ImVec2 toWindow(Vec2 world) const;
    Vec2 toWorld(ImVec2 window) const;

private:
    void toolbar(Session& session);
    void resize(dalmatian::PixelSize size);
    float unitsPerPoint() const;
    HandleSize handleSize() const;
    void navigate(Session& session, bool hovered);
    void useMouse(Session& session);
    void click(Session& session, ImVec2 position);
    void drawOverlay(Session& session, ImDrawList& list);
    void drawHandles(Session& session, ImDrawList& list);

    dalmatian::GpuDevice& gpu_;
    dalmatian::TextureId texture_ = dalmatian::TextureId::None;
    dalmatian::PixelSize size_;
    dalmatian::View view_;
    ImVec2 origin_{};
    float pixelsPerPoint_ = 1.0f;
    bool visible_ = false;
    enum class Mouse { None, Pan, Handle, Click, Box };
    Mouse mouse_ = Mouse::None;
    ImVec2 pressedAt_{};
    std::optional<ImVec2> lastClick_;
};

// Shows the running game. See docs/specs/shepherd.md §5.
class GamePanel {
public:
    explicit GamePanel(dalmatian::GpuDevice& gpu) : gpu_(gpu) {}
    ~GamePanel();
    GamePanel(const GamePanel&) = delete;
    GamePanel& operator=(const GamePanel&) = delete;

    void draw(Session& session, const TextureLookup& textures);
    // Between beginFrame and endFrame of the device only.
    void render(Session& session);

    // The game gets the input of the user.
    bool isFocused() const { return focused_; }
    bool isHovered() const { return hovered_; }
    // In the next frame. The panel then also comes to the front.
    void focus() { focusNext_ = true; }
    // Where the game is in the window of the program.
    ImRect shownArea() const { return shown_; }

private:
    void prepareTexture(dalmatian::PixelSize size);

    dalmatian::GpuDevice& gpu_;
    dalmatian::TextureId texture_ = dalmatian::TextureId::None;
    dalmatian::PixelSize size_;
    ImRect shown_{};
    bool focused_ = false;
    bool hovered_ = false;
    bool focusNext_ = false;
};

// See docs/specs/shepherd.md §4.8.
class LogPanel {
public:
    void draw(Session& session, LogHistory& log);

private:
    LogFilter filter_;
    std::vector<LogEntry> entries_;
    std::uint64_t version_ = ~std::uint64_t{0};
    std::uint64_t selected_ = 0;
};

}  // namespace mutt::shepherd::ui
