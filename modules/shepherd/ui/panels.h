#pragma once

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include "mutt/dalmatian/view.h"
#include "mutt/basset/clip_player.h"
#include "mutt/beagle/profiler.h"
#include "mutt/corgi/resource_report.h"
#include "mutt/dalmatian/render_list.h"
#include "mutt/dalmatian/text.h"
#include "mutt/papillon/localization.h"
#include "mutt/shepherd/asset_data.h"
#include "mutt/shepherd/canvas_tools.h"
#include "mutt/shepherd/export_job.h"
#include "mutt/shepherd/inspection.h"
#include "mutt/shepherd/log_view.h"
#include "mutt/shepherd/preferences.h"
#include "imgui_internal.h"
#include "mutt/shepherd/scene_queries.h"
#include "mutt/shepherd/tiled_import.h"
#include "property_controls.h"
#include "session.h"
#include "mutt/vizsla/actions.h"

namespace mutt::shepherd::ui {

// The entry of a menu that applies a difference to its prefab. If that has other prefabs inside, there is a list, from
// the innermost to the outermost.
void applyItem(Session& session, const corgi::GameObject& instance, const corgi::PrefabDifference& difference);

// See docs/specs/shepherd.md §4.3.
class HierarchyPanel {
public:
    void draw(Session& session);

private:
    void row(Session& session, corgi::GameObject& object, std::size_t index);
    void click(Session& session, Id64 id);
    void drop(Session& session, Id64 parent, int index, const ImGuiPayload& payload);
    void dropAssets(Session& session, Id64 parent);
    void prefabMenu(Session& session, const corgi::GameObject& object);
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

// See docs/specs/shepherd.md §4.5.
class AssetsPanel {
public:
    void draw(Session& session, const TextureLookup& textures);
    // Copies files of other programs into the folder that is shown.
    void import(Session& session, const std::vector<std::string>& files);
    // Both open a dialog for the selected files.
    void askToRename(Session& session);
    void askToDelete(Session& session);
    // The answer of the system's dialog for a Tiled map.
    void fileChosen(const newfoundland::FileChosenEvent& event);

private:
    enum class Task { Folder, Scene, Script, Tileset, Clip, States, Shader, Effect, Material, Strings, Rename };
    static const char* sourceType(Task task);

    void ask(Session& session, Task task);
    Result<std::string> finishTask(Session& session);
    void show(Session& session, const std::string& path);
    void open(Session& session, const std::string& path);
    void select(Session& session, const std::string& path, const std::vector<std::string>& shown);
    void moveTo(Session& session, const std::string& folder);
    void acceptMove(Session& session, const std::string& folder);
    // Makes prefabs of objects from the Hierarchy.
    void acceptObjects(Session& session, const std::string& folder);
    void createMenu(Session& session);
    void fileMenu(Session& session, const std::string& path);
    void folderRow(Session& session, const std::string& folder);
    void files(Session& session, const TextureLookup& textures);
    void file(Session& session, const TextureLookup& textures, const std::string& path,
              const std::vector<std::string>& shown, ImVec2 cell, float side);
    void picture(Session& session, const TextureLookup& textures, const std::string& path, ImVec2 low, float side);
    void nameDialog(Session& session);
    void deleteDialog(Session& session);
    void usesDialog(Session& session);
    void userList(Session& session);
    // Asks for a map, and for permission to replace files that someone has changed.
    void mapDialog(Session& session);
    void importMapAgain(Session& session, const std::string& prefab);
    // Returns whether it is done. Otherwise the dialog shows why, or which files would be lost.
    bool importMap(Session& session);
    void finishMap(Session& session, const TiledPlan& plan);

    std::string folder_ = "res://";
    std::string lastFolder_;
    std::string search_;
    std::string anchor_;
    std::string pressed_;
    std::string scrollTo_;
    std::map<std::string, labrador::AssetRef<dalmatian::Texture>> previews_;
    std::unordered_set<std::string> seen_;  // pictures of this frame
    int loading_ = 0;                       // pictures that this frame may still load

    const char* opening_ = nullptr;
    Task task_ = Task::Folder;
    std::string name_;
    // Or the clip of the first animation state, or the shader of a material.
    std::string image_;
    std::string imageSearch_;
    int size_[2] = {32, 32};
    std::string problem_;
    std::vector<std::string> users_;
    bool leaveUsers_ = false;

    std::string map_;
    std::string mapPrefab_;  // that is imported again. Empty for a new one
    std::string mapFolder_;
    std::optional<TiledPlan> mapPlan_;  // that waits for permission
};

// See docs/specs/shepherd.md §2.2.
class ProjectSettingsWindow {
public:
    void draw(Session& session);
    // Opens the window with one of its pages, such as "Export".
    void show(std::string_view page);
    bool open = false;

private:
    struct Recording {
        std::string action;
        std::size_t binding = 0;  // a new one if there is none with this number
        std::string half;         // "negative" or "positive" for a pair
        vizsla::ActionType type = vizsla::ActionType::Button;
    };

    // Lets a function change the data of a section, which returns whether it did.
    void section(Session& session, const std::string& title, const std::string& name,
                 const std::function<bool(collie::Object&)>& edit);
    // A name that others refer to, so it only changes when the user leaves the field.
    bool nameField(const char* id, const std::string& name, std::string& changed);
    void projectPage(Session& session);
    bool layers(Session& session, collie::Object& data, bool ordered, std::size_t most);
    bool interactions(collie::Object& data);
    bool inputPage(Session& session, collie::Object& data);
    bool contexts(Session& session, collie::Object& data);
    bool audioPage(Session& session, collie::Object& data);
    bool exportPage(Session& session, collie::Object& data);
    bool languagesPage(Session& session, collie::Object& data);
    bool action(const std::string& name, collie::Object& data);
    bool inputChoice(const char* id, std::string& input, vizsla::ActionType type);

    PropertyDrawer controls_;
    int page_ = 0;
    ImGuiID renaming_ = 0;
    std::string newName_;
    std::string search_;
    std::string context_ = "default";  // whose actions are shown
    std::optional<Recording> recording_;
    bool openRecording_ = false;
    // The next language to add.
    std::string language_;
    std::string strings_;
};

// The texts of the game in all its languages. See docs/specs/shepherd.md §9.6.
class StringsWindow {
public:
    void draw(Session& session);
    // Opens the window with the languages of the project, or with this file if it belongs to none.
    void show(std::string file);
    bool open = false;

private:
    struct Column {
        std::string name;
        std::string path;
        labrador::AssetRef<papillon::StringTable> table;
    };

    void load(Session& session);
    void table(Session& session);
    // The texts are in the order of the columns. nullptr if there is none.
    float rowHeight(const std::string& key, const std::vector<const std::string*>& texts) const;
    void row(Session& session, const std::string& key, const std::vector<const std::string*>& texts, float height);

    std::string file_;
    std::vector<Column> columns_;
    bool hasLanguages_ = false;
    std::vector<float> widths_;  // of the columns in the last frame
    std::string search_;
    bool onlyMissing_ = false;
    std::string newKey_;
    std::string scrollTo_;
    std::string editing_;  // the key whose text is being written
};

// Makes a folder with the finished game. See docs/specs/bernard.md §2.
class ExportWindow {
public:
    // Returns whether the user wants to export the game now. Unsaved changes have to be saved before `start`.
    bool draw(Session& session);
    void start(Session& session, const EditorHost& host);
    void folderChosen(Session& session, const newfoundland::FolderChosenEvent& event);
    // nullptr before the first export.
    ExportJob* job() { return job_.get(); }
    bool open = false;
    bool openSettings = false;  // the user wants to see the page in the project settings

private:
    static std::string folderOf(const Session& session);
    std::unique_ptr<ExportJob> job_;
    std::string problem_;
    bool choosing_ = false;
};

// See docs/specs/shepherd.md §4.5.
class PreferencesWindow {
public:
    // Returns whether the preferences have to be saved.
    bool draw(Preferences& preferences);
    bool open = false;
};

// Lets the user hear sounds and see fonts. See docs/specs/shepherd.md §9.5.
class AssetPreview {
public:
    AssetPreview(const newfoundland::Platform& platform, dalmatian::GpuDevice& gpu);
    ~AssetPreview();
    AssetPreview(const AssetPreview&) = delete;
    AssetPreview& operator=(const AssetPreview&) = delete;

    void drawSound(Session& session, const std::string& path);
    void drawFont(Session& session, const TextureLookup& textures, const std::string& path);
    // From this time, in seconds.
    void play(Session& session, const std::string& path, double from = 0.0);
    bool isPlaying(const std::string& path) const { return player_.isPlaying() && playing_ == path; }
    void update(double seconds);
    // Draws the sample text of a font that is shown. Between beginFrame and endFrame of the device only.
    Result<void> render(Session& session);
    // Lets go of the assets of a project.
    void clear();

private:
    dalmatian::GpuDevice& gpu_;
    basset::ClipPlayer player_;
    std::string playing_;
    std::string sample_;
    // The same text in three sizes.
    std::array<dalmatian::TextBlock, 3> lines_;
    dalmatian::RenderList list_;
    dalmatian::TextureId texture_ = dalmatian::TextureId::None;
    dalmatian::PixelSize size_;
    float pixelsPerPoint_ = 1.0f;
    bool drawsFont_ = false;
};

// See docs/specs/shepherd.md §4.4.
// Whether a type of asset is text that is written in another program.
bool isCode(std::string_view assetType);

class InspectorPanel {
public:
    void draw(Session& session, const TextureLookup& textures, AssetPreview& preview);

private:
    void drawObjects(Session& session, const std::vector<Id64>& objects);
    void drawComponent(Session& session, const ComponentGroup& group);
    void drawProperty(Session& session, const ComponentGroup& group, const collie::Property& property);
    void drawAddComponent(Session& session, const std::vector<Id64>& objects);
    // What the shown objects have in another way than their prefabs.
    std::vector<const corgi::PrefabDifference*> differencesOf(Session& session, const ComponentGroup& group,
                                                              const std::string& property) const;
    // A mark beside the control that was drawn last, with a menu to use the prefab again or to change it.
    void prefabMark(Session& session, const std::vector<const corgi::PrefabDifference*>& differences);
    // The entries of that menu.
    void prefabItems(Session& session, const std::vector<const corgi::PrefabDifference*>& differences);
    void drawInstance(Session& session, const corgi::GameObject& object);
    void drawAssets(Session& session, const TextureLookup& textures, AssetPreview& preview);
    void drawMaterial(Session& session, const std::string& path);

    PropertyDrawer controls_;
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
    // The canvas that is shown in place of the world, because something on it is selected. Positions are UI units then.
    const std::optional<papillon::CanvasPreview>& canvas() const { return canvas_; }

private:
    void toolbar(Session& session);
    // Shows a canvas or the world, depending on the selection.
    void chooseCanvas(Session& session);
    void canvasToolbar(Session& session);
    void drawCanvasOverlay(Session& session, ImDrawList& list);
    GameSize canvasShape(const Session& session) const;
    Vec2& viewPosition(Session& session) { return canvas_ ? canvasPosition_ : session.state.viewPosition; }
    float& viewHeight(Session& session) { return canvas_ ? canvasHeight_ : session.state.viewHeight; }
    // What a click or a box selects, from front to back.
    std::vector<Id64> objectsUnder(const Session& session, ImVec2 position) const;
    std::unique_ptr<HandleDrag> grabHandle(Session& session, Vec2 pointer) const;
    Result<void> drawGrid(dalmatian::Renderer2D& renderer, const dalmatian::RenderTarget& target, float step) const;
    void resize(dalmatian::PixelSize size);
    float unitsPerPoint() const;
    HandleSize handleSize() const;
    void navigate(Session& session, bool hovered);
    void useMouse(Session& session);
    void click(Session& session, ImVec2 position);
    bool beginStroke(Session& session, Vec2 pointer);
    void finishStroke(Session& session);
    // The cells that the tile tool would change.
    void drawPainting(Session& session, const TextureLookup& textures, ImDrawList& list);
    void drawOverlay(Session& session, ImDrawList& list);
    void drawHandles(Session& session, ImDrawList& list);
    void drawBox(ImDrawList& list) const;
    void drawBounds(const Session& session, ImDrawList& list);
    void drawReaches(const Session& session, ImDrawList& list);
    // The particles of selected objects move, although no game runs.
    void playEmitters(Session& session);
    void emitterToolbar(Session& session);

    dalmatian::GpuDevice& gpu_;
    dalmatian::TextureId texture_ = dalmatian::TextureId::None;
    dalmatian::PixelSize size_;
    dalmatian::View view_;
    ImVec2 origin_{};
    float pixelsPerPoint_ = 1.0f;
    bool visible_ = false;
    enum class Mouse { None, Pan, Handle, Paint, Click, Box };
    Mouse mouse_ = Mouse::None;
    ImVec2 pressedAt_{};
    std::optional<ImVec2> lastClick_;
    std::vector<Handle<corgi::Component>> emitters_;  // that play, in the world of the document

    std::optional<papillon::CanvasPreview> canvas_;
    Id64 canvasId_;
    Vec2 canvasPosition_;
    float canvasHeight_ = 1.0f;
    std::string canvasShape_;  // the name of one of canvasShapes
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

// Paints tilemaps in the Scene view, and edits tilesets. See docs/specs/shepherd.md §4.6.
class TilesPanel {
public:
    // The keys belong to the tools while the panel can be seen, unless a game has the keyboard.
    void draw(Session& session, const TextureLookup& textures, bool useKeys);
    // Shows this tileset in the next frame.
    void show(std::string tileset);

private:
    enum class Others { Show, Dim, Hide };

    void keys(Session& session);
    void chooseLayer(Session& session);
    void showLayers(Session& session) const;
    void paintPage(Session& session, const TextureLookup& textures);
    void tilesetPage(Session& session, const TextureLookup& textures);
    void sizes(Session& session);
    void drawTile(Session& session, const TextureLookup& textures);
    void tileProperties(Session& session);
    void tilesetCombo(Session& session);
    // Mirrors or turns the tiles that are painted.
    struct Change;
    static const std::array<Change, 3> changes;
    void changeBlock(Session& session, const Change& change);
    // Which part of a combined tileset the palette shows.
    const dachshund::Tileset::Part& choosePart(const dachshund::Tileset& tileset);
    // Loads tileset_ again if it has changed. Returns nullptr if it cannot be shown.
    const dachshund::Tileset* load(Session& session);
    // All tiles as in the image. Returns the tile under the pointer, or -1.
    int palette(const char* id, const dachshund::Tileset& tileset, const TextureLookup& textures, ImVec2 size,
                const std::function<void(ImDrawList& list, int tile, const ImRect& area)>& mark);
    void setCollision(Session& session, std::vector<int> tiles, dachshund::Tile collision) const;

    std::vector<TileLayer> layers_;
    std::vector<Id64> lastSelection_;
    Others others_ = Others::Dim;
    float zoom_ = 2.0f;
    int pressed_ = -1;

    std::string tileset_;
    std::string layerTileset_;
    std::size_t part_ = 0;
    std::string search_;
    bool showTileset_ = false;
    labrador::AssetRef<dachshund::Tileset> loaded_;
    std::uint32_t loadedVersion_ = 0;
    TilesetData data_{};
    // While the mouse marks tiles as solid or not solid.
    std::vector<int> marked_;
    bool markSolid_ = true;
    int tile_ = 0;
    // The next property to add.
    std::string property_;
    int propertyKind_ = 0;
    // The corners of a shape that has too few of them to be saved.
    bool drawing_ = false;
    std::vector<Vec2> points_;
    std::optional<std::size_t> corner_;
};

// The lists of a file with animation states. See docs/specs/shepherd.md §9.5.
class StatesEditor {
public:
    void draw(Session& session, const std::string& path);

private:
    void parameters(Session& session, StatesData& data);
    void states(Session& session, StatesData& data);
    void transitions(StatesData& data);
    // Returns whether it changed.
    bool condition(const StatesData& data, poodle::AnimationStates::Condition& condition);

    std::string path_;
    labrador::AssetRef<poodle::AnimationStates> loaded_;
    std::uint32_t version_ = 0;
    StatesData data_{};
    std::string search_;
    const char* change_ = nullptr;  // the name of the command, if there is one in this frame
};

// Edits animation clips. See docs/specs/shepherd.md §4.7.
class AnimationPanel {
public:
    void draw(Session& session, const TextureLookup& textures, double seconds);
    void show(std::string clip);
    // Whether the Delete key is for the frames.
    bool wantsDelete() const { return focused_ && !selected_.empty(); }
    void deleteFrames(Session& session);

private:
    bool showsStates(Session& session) const;
    bool load(Session& session);
    void change(Session& session, const std::string& name, ClipData data) const;
    void settings(Session& session);
    void image(Session& session, const TextureLookup& textures);
    void timeline(Session& session, const TextureLookup& textures);
    void preview(const TextureLookup& textures, double seconds);
    void insert(Session& session, const Rect& region, std::size_t place) const;
    void drop(Session& session, std::size_t place);

    // Or a file with states.
    std::string clip_;
    std::string search_;
    StatesEditor states_;
    std::string event_;
    labrador::AssetRef<poodle::Clip> loaded_;
    std::uint32_t loadedVersion_ = 0;
    ClipData data_{};
    int frameSize_[2] = {32, 32};
    int pressed_ = -1;  // the part of the image
    std::vector<std::size_t> selected_;
    std::size_t anchor_ = 0;
    double duration_ = 0.1;
    double time_ = 0.0;
    bool playing_ = true;
    bool loop_ = true;
    bool focused_ = false;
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

// See docs/specs/shepherd.md §4.8.
class StatsPanel {
public:
    // The second one has the numbers of the editor itself.
    void draw(Session& session, const beagle::Statistics& editor);

private:
    void numbers(const Session& session, const beagle::Statistics& editor);
    void profile(Session& session);
    void frameBars(const beagle::ProfileCapture& capture);
    void totals(const beagle::ProfileCapture& capture);
    void resources(Session& session);
    void rows(const beagle::Statistics& statistics, bool ofEditor);

    // What the graph shows.
    std::string chosen_ = "greyhound/frame";
    bool ofEditor_ = false;

    int frames_ = beagle::Profiler::usualFrames;
    std::size_t frame_ = 0;  // of the capture
    beagle::ProfileKind kind_ = beagle::ProfileKind::Phase;
    // Made from the capture once it is complete.
    bool outdated_ = true;
    std::vector<beagle::ProfileNode> tree_;
    std::vector<beagle::ProfileTotal> totals_;

    std::optional<corgi::ResourceReport> report_;
    int reportShown_ = 0;  // the last frame in which it was visible
};

}  // namespace mutt::shepherd::ui
