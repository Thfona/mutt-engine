#include <algorithm>

#include "mutt/beagle/log.h"
#include "panels.h"

namespace mutt::shepherd::ui {

GamePanel::~GamePanel() {
    if (texture_ != dalmatian::TextureId::None) {
        gpu_.destroyTexture(texture_);
    }
}

void GamePanel::prepareTexture(dalmatian::PixelSize size) {
    if (size == size_ && texture_ != dalmatian::TextureId::None) {
        return;
    }
    if (texture_ != dalmatian::TextureId::None) {
        gpu_.destroyTexture(texture_);
        texture_ = dalmatian::TextureId::None;
    }
    size_ = size;
    if (const auto texture = gpu_.createTexture({.size = size, .target = true})) {
        texture_ = *texture;
    } else {
        beagle::logger().writeRepeating("shepherd.game", beagle::Severity::Error, "shepherd", texture.error().text());
    }
}

void GamePanel::draw(Session& session, const TextureLookup& textures) {
    if (std::exchange(focusNext_, false)) {
        ImGui::SetNextWindowFocus();
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {4.0f, 4.0f});
    const bool visible = ImGui::Begin("Game", nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    focused_ = hovered_ = false;
    if (visible) {
        const std::vector<GameSize> sizes = gameSizes(session.windowShape());
        auto chosen = std::ranges::find(sizes, session.state.gameSize, &GameSize::name);
        chosen = chosen == sizes.end() ? sizes.begin() : chosen;
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
        if (beginCombo("##size", chosen->name.c_str())) {
            for (const GameSize& size : sizes) {
                if (ImGui::Selectable(size.name.c_str(), &size == &*chosen)) {
                    session.state.gameSize = size.name;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("The size of the game's window");

        const ImVec2 area = ImGui::GetContentRegionAvail();
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        if (area.x >= 1.0f && area.y >= 1.0f) {
            const float scale = std::max(ImGui::GetIO().DisplayFramebufferScale.x, 0.1f);
            GameArea game = fitGame(*chosen, {std::max(1, static_cast<int>(area.x * scale)),
                                              std::max(1, static_cast<int>(area.y * scale))});
            const ImVec2 low{origin.x + game.shown.x / scale, origin.y + game.shown.y / scale};
            shown_ = {low, {low.x + game.shown.width / scale, low.y + game.shown.height / scale}};
            game.shown.x = low.x * scale;
            game.shown.y = low.y * scale;
            session.gamePlatform().setArea(game);
            if (session.game()) {
                prepareTexture(game.size);
            }
            // Takes the clicks, so that they give the focus to this panel and do nothing else.
            ImGui::InvisibleButton("View", area,
                                   ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle |
                                       ImGuiButtonFlags_MouseButtonRight);
            const bool onPanel = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
            hovered_ = onPanel && shown_.Contains(ImGui::GetMousePos());
            ImDrawList& list = *ImGui::GetWindowDrawList();
            if (session.game()) {
                focused_ = ImGui::IsWindowFocused();
                // While the game is suspended, the mouse belongs to the editor.
                if (hovered_ && focused_ && !session.game()->isSuspended() &&
                    !session.gamePlatform().isCursorVisible()) {
                    ImGui::SetMouseCursor(ImGuiMouseCursor_None);
                }
                list.AddRectFilled(origin, {origin.x + area.x, origin.y + area.y}, IM_COL32(0, 0, 0, 255));
                if (texture_ != dalmatian::TextureId::None) {
                    if (const ImTextureID image = textures(texture_); image != ImTextureID_Invalid) {
                        list.AddImage(ImTextureRef(image), shown_.Min, shown_.Max);
                    }
                }
            } else {
                const char* text = "Press F5 to play the scene.";
                const ImVec2 size = ImGui::CalcTextSize(text);
                list.AddText({origin.x + (area.x - size.x) / 2, origin.y + (area.y - size.y) / 2},
                             ImGui::GetColorU32(ImGuiCol_TextDisabled), text);
            }
        }
    }
    ImGui::End();
}

void GamePanel::render(Session& session) {
    PlaySession* game = session.game();
    if (!game) {
        return;
    }
    // The panel may never have been shown.
    prepareTexture(session.gamePlatform().area().size);
    if (texture_ != dalmatian::TextureId::None) {
        game->setTarget({texture_, size_, dalmatian::TextureFormat::Rgba8});
        game->draw();
    }
}

}  // namespace mutt::shepherd::ui
