#pragma once

#include <functional>
#include <string>
#include <string_view>

#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"
#include "mutt/basenji/id.h"
#include "mutt/basenji/math.h"
#include "mutt/dalmatian/gpu_device.h"

// Small helpers around Dear ImGui that all panels share.

namespace mutt::shepherd::ui {

inline ImVec2 toGui(Vec2 v) { return {v.x, v.y}; }
inline Vec2 fromGui(ImVec2 v) { return {v.x, v.y}; }
inline ImU32 toGui(Color color) { return color.toRgba8(); }

// Names of data that is dragged from one panel to another.
inline constexpr const char* draggedObjects = "MUTT_OBJECTS";  // an array of Id64

struct Colors {
    static constexpr ImU32 selection = IM_COL32(255, 160, 40, 255);
    static constexpr ImU32 xAxis = IM_COL32(235, 80, 80, 255);
    static constexpr ImU32 yAxis = IM_COL32(110, 200, 80, 255);
    static constexpr ImU32 both = IM_COL32(240, 200, 60, 255);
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
void warningIcon(const std::string& tooltip);
// A square button with an arrow that turns back.
bool resetButton(const char* id);

enum class Glyph { Empty, Camera, Collider, Script };
void drawGlyph(ImDrawList& list, Glyph glyph, ImVec2 center, float radius, ImU32 color);

// A text field that reports every change, so that nothing is lost when the user clicks somewhere else.
bool textField(const char* label, std::string& text, bool multiline = false, const char* hint = nullptr);

bool beginCombo(const char* label, const char* shown, ImGuiComboFlags flags = 0);

// Buttons at the end of a dialog.
bool dialogButton(const char* label, bool enabled = true);

}  // namespace mutt::shepherd::ui
