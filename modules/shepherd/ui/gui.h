#pragma once

#include <array>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"
#include "mutt/basenji/id.h"
#include "mutt/basenji/math.h"
#include "mutt/dachshund/tilemap.h"
#include "mutt/dalmatian/gpu_device.h"
#include "mutt/dalmatian/texture.h"
#include "mutt/labrador/asset.h"

// Small helpers around Dear ImGui that all panels share.

namespace mutt::shepherd::ui {

inline ImVec2 toGui(Vec2 v) { return {v.x, v.y}; }
inline Vec2 fromGui(ImVec2 v) { return {v.x, v.y}; }
inline ImU32 toGui(Color color) { return color.toRgba8(); }

// Names of data that is dragged from one panel to another.
inline constexpr const char* draggedObjects = "MUTT_OBJECTS";  // an array of Id64
inline constexpr const char* draggedAssets = "MUTT_ASSETS";    // paths, each with a line break after it
// The paths of files that are being dragged. Empty if it is something else, or nullptr.
std::vector<std::string> draggedPaths(const ImGuiPayload* payload);
// The objects that are being dragged.
std::vector<Id64> draggedIds(const ImGuiPayload& payload);
void dragPaths(const std::vector<std::string>& paths);

// Finds what Dear ImGui needs to show a texture of the engine.
using TextureLookup = std::function<ImTextureID(dalmatian::TextureId)>;
// Shows an image as large as it fits, with its own shape. Nothing if it is not loaded.
void drawTexture(const TextureLookup& textures, const labrador::AssetRef<dalmatian::Texture>& texture, ImVec2 area);

// While it exists, parts of this image are drawn as in the game: with sharp pixels, unless its settings say otherwise.
class ImageFilter {
public:
    ImageFilter(ImDrawList& list, const labrador::AssetRef<dalmatian::Texture>& texture);
    ~ImageFilter();
    ImageFilter(const ImageFilter&) = delete;
    ImageFilter& operator=(const ImageFilter&) = delete;

private:
    ImDrawList& list_;
    bool sharp_;
};
// A part of an image, in pixels from its top left, between corners that begin at its top left and go clockwise.
// Where the corners of a picture are when it lies like this in an area. All are clockwise from the top left.
std::array<ImVec2, 4> orientedCorners(const std::array<ImVec2, 4>& corners, const dachshund::TileOrientation& orientation);
void drawPart(ImDrawList& list, const TextureLookup& textures, const labrador::AssetRef<dalmatian::Texture>& texture,
              const Rect& part, const std::array<ImVec2, 4>& corners, ImU32 tint = IM_COL32_WHITE);

struct Colors {
    static constexpr ImU32 selection = IM_COL32(255, 160, 40, 255);
    static constexpr ImU32 xAxis = IM_COL32(235, 80, 80, 255);
    static constexpr ImU32 yAxis = IM_COL32(110, 200, 80, 255);
    static constexpr ImU32 both = IM_COL32(240, 200, 60, 255);
    static constexpr ImU32 bounds = IM_COL32(90, 170, 255, 255);
    static constexpr ImU32 prefab = IM_COL32(125, 190, 255, 255);
    static constexpr ImU32 active = IM_COL32(255, 255, 255, 255);
    static constexpr ImVec4 playing{0.25f, 0.75f, 0.4f, 1.0f};
    static constexpr ImVec4 paused{0.9f, 0.65f, 0.2f, 1.0f};
    static constexpr ImVec4 warning{1.0f, 0.75f, 0.25f, 1.0f};
    static constexpr ImVec4 error{1.0f, 0.45f, 0.4f, 1.0f};
};

// Fonts, colours, and behaviour. Called once after the context was created.
void setUpGui(float scale);

// Text that looks bold, because there is only one font.
void boldText(std::string_view text);
// A button that stays pressed.
bool toggle(const char* label, bool on, const char* tooltip, ImVec2 size = {});
void warningIcon(const std::string& tooltip);
// A square button with an arrow that turns back.
bool resetButton(const char* id);

enum class Glyph { Empty, Camera, Collider, Script, Folder, File };
void drawGlyph(ImDrawList& list, Glyph glyph, ImVec2 center, float radius, ImU32 color);

// A text field that reports every change, so that nothing is lost when the user clicks somewhere else.
bool textField(const char* label, std::string& text, bool multiline = false, const char* hint = nullptr);

// These report a change once the user has finished it, for values that others refer to or that are written to a file at
// once. Escape gives it up.
bool finishedText(const char* label, const std::string& text, std::string& changed, const char* hint = nullptr);
bool finishedNumber(const char* label, double& number, const char* format = "%.3g");

bool beginCombo(const char* label, const char* shown, ImGuiComboFlags flags = 0);

// The search box at the top of a list of choices. It is emptied and gets the keyboard when the list opens.
void searchBox(std::string& search);

// A dialog in the middle of the window. Without a result, nothing has to be ended.
bool beginDialog(const char* name);
void dialogText(const std::string& text);
// The user wants to leave without a change.
bool escape();
// Buttons at the end of a dialog.
bool dialogButton(const char* label, bool enabled = true);

}  // namespace mutt::shepherd::ui
