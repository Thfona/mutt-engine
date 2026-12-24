#include "gui.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <filesystem>

#include "imgui_internal.h"
#include "interface_font.h"

namespace mutt::shepherd::ui {

void setUpGui(float scale) {
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    // Dragging inside a panel must never move the panel.
    io.ConfigWindowsMoveFromTitleBarOnly = true;

    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.FrameRounding = 3.0f;
    style.GrabRounding = 3.0f;
    style.PopupRounding = 4.0f;
    style.WindowRounding = 4.0f;
    style.TabRounding = 3.0f;
    style.FramePadding = {6.0f, 4.0f};
    style.ItemSpacing = {8.0f, 5.0f};
    style.WindowMenuButtonPosition = ImGuiDir_None;
    ImVec4* colors = style.Colors;
    colors[ImGuiCol_WindowBg] = {0.13f, 0.14f, 0.16f, 1.0f};
    colors[ImGuiCol_PopupBg] = {0.16f, 0.17f, 0.19f, 1.0f};
    colors[ImGuiCol_MenuBarBg] = {0.10f, 0.11f, 0.13f, 1.0f};
    colors[ImGuiCol_TitleBg] = colors[ImGuiCol_TitleBgActive] = {0.10f, 0.11f, 0.13f, 1.0f};
    colors[ImGuiCol_FrameBg] = {0.20f, 0.22f, 0.25f, 1.0f};
    colors[ImGuiCol_FrameBgHovered] = {0.26f, 0.29f, 0.33f, 1.0f};
    colors[ImGuiCol_FrameBgActive] = {0.30f, 0.34f, 0.40f, 1.0f};
    colors[ImGuiCol_Button] = {0.25f, 0.28f, 0.33f, 1.0f};
    style.ScaleAllSizes(scale);
    style.FontSizeBase = 16.0f;
    style.FontScaleDpi = scale;

    ImFontConfig anta;
    anta.FontDataOwnedByAtlas = false;
    ImFormatString(anta.Name, IM_COUNTOF(anta.Name), "Anta");
    // Dear ImGui only reads the data, although it takes a pointer that could change it.
    io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(resources::interface_font),
                                   static_cast<int>(sizeof(resources::interface_font)), 0.0f, &anta);
    // Characters that Anta lacks come from the font of Dear ImGui, and then from one of the system where there is one.
    ImFontConfig merge;
    merge.MergeMode = true;
    io.Fonts->AddFontDefaultVector(&merge);
    for (const char* path : {"C:/Windows/Fonts/segoeui.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
                             "/usr/share/fonts/TTF/DejaVuSans.ttf", "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf"}) {
        std::error_code ignored;
        if (std::filesystem::is_regular_file(path, ignored)) {
            io.Fonts->AddFontFromFileTTF(path, 0.0f, &merge);
            break;
        }
    }
    // For games in Japanese, Chinese, and Korean.
    for (const char* path : {"C:/Windows/Fonts/msgothic.ttc", "C:/Windows/Fonts/msyh.ttc", "C:/Windows/Fonts/malgun.ttf",
                             "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
                             "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc"}) {
        std::error_code ignored;
        if (std::filesystem::is_regular_file(path, ignored)) {
            io.Fonts->AddFontFromFileTTF(path, 0.0f, &merge);
        }
    }
}

void boldText(std::string_view text) {
    ImGui::TextUnformatted(text.data(), text.data() + text.size());
    const ImVec2 position = ImGui::GetItemRectMin();
    ImGui::GetWindowDrawList()->AddText({position.x + std::max(1.0f, ImGui::GetFontSize() / 20.0f), position.y},
                                        ImGui::GetColorU32(ImGuiCol_Text), text.data(), text.data() + text.size());
}

void warningIcon(const std::string& tooltip) {
    const float size = ImGui::GetFontSize();
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::Dummy({size, size});
    ImDrawList& list = *ImGui::GetWindowDrawList();
    const ImU32 color = ImGui::GetColorU32(Colors::warning);
    list.AddTriangleFilled({at.x + size * 0.5f, at.y + size * 0.08f}, {at.x + size * 0.95f, at.y + size * 0.9f},
                           {at.x + size * 0.05f, at.y + size * 0.9f}, color);
    const ImU32 mark = IM_COL32(30, 30, 30, 255);
    list.AddLine({at.x + size * 0.5f, at.y + size * 0.35f}, {at.x + size * 0.5f, at.y + size * 0.65f}, mark, size * 0.1f);
    list.AddCircleFilled({at.x + size * 0.5f, at.y + size * 0.78f}, size * 0.06f, mark);
    ImGui::SetItemTooltip("%s", tooltip.c_str());
}

bool resetButton(const char* id) {
    const float size = ImGui::GetFrameHeight();
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const bool pressed = ImGui::InvisibleButton(id, {size, size});
    const ImU32 color = ImGui::GetColorU32(ImGui::IsItemHovered() ? ImGuiCol_Text : ImGuiCol_TextDisabled);
    ImGui::SetItemTooltip("Reset to the default");
    ImDrawList& list = *ImGui::GetWindowDrawList();
    const ImVec2 center{at.x + size * 0.5f, at.y + size * 0.5f};
    const float radius = size * 0.24f;
    list.PathArcTo(center, radius, -2.6f, 2.4f);
    list.PathStroke(color, size * 0.06f);
    const ImVec2 tip{center.x + radius * std::cos(-2.6f), center.y + radius * std::sin(-2.6f)};
    const float head = size * 0.15f;
    list.AddTriangleFilled({tip.x - head, tip.y - head * 0.4f}, {tip.x + head, tip.y + head * 0.1f},
                           {tip.x - head * 0.6f, tip.y + head * 1.3f}, color);
    return pressed;
}

void drawGlyph(ImDrawList& list, Glyph glyph, ImVec2 center, float radius, ImU32 color) {
    const float line = std::max(1.0f, radius * 0.15f);
    const auto at = [&](float x, float y) { return ImVec2{center.x + x * radius, center.y + y * radius}; };
    switch (glyph) {
        case Glyph::Camera:
            list.AddRectFilled(at(-0.8f, -0.45f), at(0.35f, 0.45f), color, radius * 0.15f);
            list.AddTriangleFilled(at(0.35f, 0.0f), at(0.85f, -0.4f), at(0.85f, 0.4f), color);
            break;
        case Glyph::Collider: list.AddRect(at(-0.6f, -0.6f), at(0.6f, 0.6f), color, 0.0f, line); break;
        case Glyph::Folder:
            list.AddRectFilled(at(-0.8f, -0.6f), at(-0.1f, 0.0f), color, radius * 0.12f);
            list.AddRectFilled(at(-0.8f, -0.4f), at(0.8f, 0.6f), color, radius * 0.12f);
            break;
        case Glyph::File: list.AddRect(at(-0.6f, -0.8f), at(0.6f, 0.8f), color, radius * 0.12f, line); break;
        case Glyph::Script:
            for (const float y : {-0.5f, -0.17f, 0.17f, 0.5f}) {
                list.AddLine(at(-0.55f, y), at(y == 0.17f ? 0.2f : 0.55f, y), color, line);
            }
            break;
        case Glyph::Empty:
            list.AddLine(at(-0.6f, 0), at(0.6f, 0), color, line);
            list.AddLine(at(0, -0.6f), at(0, 0.6f), color, line);
            break;
    }
}

bool beginCombo(const char* label, const char* shown, ImGuiComboFlags flags) {
    const bool open = ImGui::BeginCombo(label, shown, flags);
    if (!open) {
        // Dear ImGui does not tell its test hooks about these. The macro needs the name g.
        [[maybe_unused]] ImGuiContext& g = *ImGui::GetCurrentContext();
        IMGUI_TEST_ENGINE_ITEM_INFO(ImGui::GetItemID(), label, 0);
    }
    return open;
}

bool textField(const char* label, std::string& text, bool multiline, const char* hint) {
    if (multiline) {
        return ImGui::InputTextMultiline(label, &text, {ImGui::CalcItemWidth(), ImGui::GetTextLineHeight() * 4.5f});
    }
    return ImGui::InputTextWithHint(label, hint ? hint : "", &text, ImGuiInputTextFlags_AutoSelectAll);
}

bool finishedText(const char* label, const std::string& text, std::string& changed, const char* hint) {
    std::string shown = text;
    ImGui::InputTextWithHint(label, hint ? hint : "", &shown, ImGuiInputTextFlags_AutoSelectAll);
    if (!ImGui::IsItemDeactivatedAfterEdit() || shown == text) {
        return false;
    }
    changed = std::move(shown);
    return true;
}

bool finishedNumber(const char* label, double& number, const char* format) {
    double shown = number;
    ImGui::InputDouble(label, &shown, 0.0, 0.0, format, ImGuiInputTextFlags_AutoSelectAll);
    if (!ImGui::IsItemDeactivatedAfterEdit() || shown == number || !std::isfinite(shown)) {
        return false;
    }
    number = shown;
    return true;
}

bool dialogButton(const char* label, bool enabled) {
    ImGui::BeginDisabled(!enabled);
    const bool pressed = ImGui::Button(label, {std::max(ImGui::GetFontSize() * 6.0f, 0.0f), 0.0f});
    ImGui::EndDisabled();
    ImGui::SameLine();
    return pressed;
}

// The search box at the top of a list of choices.
void searchBox(std::string& search) {
    if (ImGui::IsWindowAppearing()) {
        search.clear();
        ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##search", "Search", &search);
}

bool beginDialog(const char* name) {
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
    return ImGui::BeginPopupModal(name, nullptr, ImGuiWindowFlags_AlwaysAutoResize);
}

void dialogText(const std::string& text) {
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.0f);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
}

bool escape() { return ImGui::IsKeyPressed(ImGuiKey_Escape, false); }

std::vector<std::string> draggedPaths(const ImGuiPayload* payload) {
    std::vector<std::string> paths;
    if (!payload || !payload->IsDataType(draggedAssets)) {
        return paths;
    }
    std::string_view text(static_cast<const char*>(payload->Data), static_cast<std::size_t>(payload->DataSize));
    for (auto end = text.find('\n'); end != std::string_view::npos; end = text.find('\n')) {
        paths.emplace_back(text.substr(0, end));
        text.remove_prefix(end + 1);
    }
    return paths;
}

std::vector<Id64> draggedIds(const ImGuiPayload& payload) {
    std::vector<Id64> ids(static_cast<std::size_t>(payload.DataSize) / sizeof(Id64));
    if (!ids.empty()) {
        std::memcpy(ids.data(), payload.Data, ids.size() * sizeof(Id64));
    }
    return ids;
}

void dragPaths(const std::vector<std::string>& paths) {
    std::string text;
    for (const std::string& path : paths) {
        text += path + '\n';
    }
    ImGui::SetDragDropPayload(draggedAssets, text.data(), text.size());
}

void drawTexture(const TextureLookup& textures, const labrador::AssetRef<dalmatian::Texture>& texture, ImVec2 area) {
    if (!texture || !textures) {
        return;
    }
    const ImTextureID id = textures(texture->place().texture);
    if (id == ImTextureID_Invalid) {
        return;
    }
    const auto width = static_cast<float>(texture->size().width);
    const auto height = static_cast<float>(texture->size().height);
    const float scale = std::min(area.x / std::max(width, 1.0f), area.y / std::max(height, 1.0f));
    const Rect part = texture->textureArea({0, 0, width, height});
    const ImageFilter filter(*ImGui::GetWindowDrawList(), texture);
    ImGui::Image(ImTextureRef(id), {width * scale, height * scale}, {part.x, part.y},
                 {part.x + part.width, part.y + part.height});
}

ImageFilter::ImageFilter(ImDrawList& list, const labrador::AssetRef<dalmatian::Texture>& texture)
    // Without a GPU, there is nothing that could change the filter.
    : list_(list),
      sharp_(ImGui::GetPlatformIO().DrawCallback_SetSamplerNearest && texture &&
             texture->filter() == dalmatian::Filter::Nearest) {
    if (sharp_) {
        list_.AddCallback(ImGui::GetPlatformIO().DrawCallback_SetSamplerNearest, nullptr);
    }
}

ImageFilter::~ImageFilter() {
    if (sharp_) {
        list_.AddCallback(ImGui::GetPlatformIO().DrawCallback_SetSamplerLinear, nullptr);
    }
}

std::array<ImVec2, 4> orientedCorners(const std::array<ImVec2, 4>& corners,
                                      const dachshund::TileOrientation& orientation) {
    std::array<ImVec2, 4> result = corners;
    // A quarter turn counterclockwise moves the top left of the picture to the bottom left.
    const auto turns = static_cast<std::size_t>(orientation.rotation / 90);
    for (std::size_t i = 0; i < result.size(); ++i) {
        result[i] = corners[(i + 4 - turns) % 4];
    }
    if (orientation.flipX) {
        std::swap(result[0], result[1]);
        std::swap(result[2], result[3]);
    }
    return result;
}

void drawPart(ImDrawList& list, const TextureLookup& textures, const labrador::AssetRef<dalmatian::Texture>& texture,
              const Rect& part, const std::array<ImVec2, 4>& corners, ImU32 tint) {
    if (!texture || !textures) {
        return;
    }
    const ImTextureID id = textures(texture->place().texture);
    if (id == ImTextureID_Invalid) {
        return;
    }
    const Rect area = texture->textureArea(part);
    const Vec2 end = area.max();
    list.AddImageQuad(ImTextureRef(id), corners[0], corners[1], corners[2], corners[3], {area.x, area.y},
                      {end.x, area.y}, {end.x, end.y}, {area.x, end.y}, tint);
}

bool toggle(const char* label, bool on, const char* tooltip, ImVec2 size) {
    if (on) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_HeaderActive));
    }
    const bool pressed = ImGui::Button(label, size);
    if (on) {
        ImGui::PopStyleColor();
    }
    ImGui::SetItemTooltip("%s", tooltip);
    return pressed;
}

}  // namespace mutt::shepherd::ui
