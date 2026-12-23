#include <imgui.h>

#include "mutt/shepherd/editor_module.h"

// What the sample adds to the editor. It is a library of its own, so that the game does not contain it.

namespace {

// A speed in full turns per second, with a button for the other direction.
void drawTurnRate(mutt::shepherd::PropertyEdit& edit) {
    const float gap = ImGui::GetStyle().ItemInnerSpacing.x;
    const float button = ImGui::CalcTextSize("Reverse").x + ImGui::GetStyle().FramePadding.x * 2.0f;
    const auto degrees = edit.get<float>();
    float turns = degrees / 360.0f;
    ImGui::SetNextItemWidth(ImGui::CalcItemWidth() - button - gap);
    if (ImGui::DragFloat("##turns", &turns, 0.01f, 0.0f, 0.0f, edit.isMixed() ? "mixed" : "%.2f turns/s")) {
        edit.set(turns * 360.0f);
    }
    ImGui::SameLine(0.0f, gap);
    if (ImGui::Button("Reverse")) {
        edit.set(-degrees);
    }
}

class SpinnerEditor final : public mutt::shepherd::EditorModule {
public:
    void registerControls(mutt::shepherd::PropertyControls& controls) override {
        controls.add("turnRate", drawTurnRate);
    }
};

}  // namespace

MUTT_GAME_EDITOR_MODULE(spinner_editor, SpinnerEditor);
