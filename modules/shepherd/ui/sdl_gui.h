#pragma once

#include <memory>
#include <optional>

#include "gui.h"
#include "mutt/basenji/result.h"
#include "mutt/newfoundland/platform.h"

namespace mutt::shepherd::ui {

// Connects Dear ImGui to the window and the GPU through its official backends for SDL3 and SDL_GPU.
class SdlGui {
public:
    // Draws to the window. Without a platform, it draws to textures of the format Rgba8, for pictures in tests.
    static Result<std::unique_ptr<SdlGui>> create(newfoundland::Platform* platform, newfoundland::WindowId window,
                                                  dalmatian::GpuDevice& gpu);
    ~SdlGui();
    SdlGui(const SdlGui&) = delete;
    SdlGui& operator=(const SdlGui&) = delete;

    // Call it before ImGui::NewFrame.
    void beginFrame();
    // Draws the result of ImGui::Render. Between beginFrame and endFrame of the device only.
    Result<void> draw(const dalmatian::RenderTarget& target);

    ImTextureID texture(dalmatian::TextureId id) const;

private:
    explicit SdlGui(dalmatian::GpuDevice& gpu) : gpu_(gpu) {}

    dalmatian::GpuDevice& gpu_;
    newfoundland::Platform* platform_ = nullptr;
    bool hasContext_ = false;
    bool hasRenderer_ = false;
    bool hasWindow_ = false;
};

// How much larger everything should be on this display, in the units of the window. 1 without a window.
float displayScale(newfoundland::Platform& platform, newfoundland::WindowId window);

}  // namespace mutt::shepherd::ui
