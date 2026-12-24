#include "sdl_gui.h"

#include <string>

#include "gpu_interop.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlgpu3.h"
#include "sdl_interop.h"

namespace mutt::shepherd::ui {

using dalmatian::interop::sdlCommands;
using dalmatian::interop::sdlDevice;

Result<std::unique_ptr<SdlGui>> SdlGui::create(newfoundland::Platform* platform, newfoundland::WindowId window,
                                               dalmatian::GpuDevice& gpu) {
    std::unique_ptr<SdlGui> gui(new SdlGui(gpu));
    if (!sdlDevice(gpu)) {
        return Error(ErrorCode::Unavailable, "the editor needs a GPU");
    }
    ImGui::CreateContext();
    gui->hasContext_ = true;
    float scale = 1.0f;
    ImGui_ImplSDLGPU3_InitInfo info;
    info.Device = sdlDevice(gpu);
    info.ColorTargetFormat = dalmatian::interop::sdlFormat(dalmatian::TextureFormat::Rgba8);
    if (platform) {
        SDL_Window* sdlWindow = newfoundland::interop::sdlWindow(*platform, window);
        if (!sdlWindow || !ImGui_ImplSDL3_InitForSDLGPU(sdlWindow)) {
            return Error(ErrorCode::Unavailable, "the user interface could not use the window");
        }
        info.ColorTargetFormat = SDL_GetGPUSwapchainTextureFormat(info.Device, sdlWindow);
        gui->platform_ = platform;
        gui->hasWindow_ = true;
        // Gamepads are for the game.
        ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_Manual, nullptr, 0);
        newfoundland::interop::setEventHook(*platform,
                                            [](const SDL_Event& event) { ImGui_ImplSDL3_ProcessEvent(&event); });
        scale = displayScale(*platform, window);
    }
    if (!ImGui_ImplSDLGPU3_Init(&info)) {
        return Error(ErrorCode::Unavailable, "the user interface could not use the GPU");
    }
    gui->hasRenderer_ = true;
    setUpGui(scale);
    return gui;
}

SdlGui::~SdlGui() {
    if (platform_) {
        newfoundland::interop::setEventHook(*platform_, {});
    }
    if (hasRenderer_) {
        SDL_WaitForGPUIdle(sdlDevice(gpu_));
        ImGui_ImplSDLGPU3_Shutdown();
    }
    if (hasWindow_) {
        ImGui_ImplSDL3_Shutdown();
    }
    if (hasContext_) {
        ImGui::DestroyContext();
    }
}

void SdlGui::beginFrame() {
    ImGui_ImplSDLGPU3_NewFrame();
    if (hasWindow_) {
        ImGui_ImplSDL3_NewFrame();
        // A running game may have ended the text input, which it shares with the fields of the editor.
        SDL_Window* window = ImGui::GetIO().WantTextInput ? SDL_GetKeyboardFocus() : nullptr;
        if (window && !SDL_TextInputActive(window)) {
            SDL_StartTextInput(window);
        }
    }
}

Result<void> SdlGui::draw(const dalmatian::RenderTarget& target) {
    ImDrawData* data = ImGui::GetDrawData();
    SDL_GPUCommandBuffer* commands = sdlCommands(gpu_);
    SDL_GPUTexture* texture = dalmatian::interop::sdlTarget(gpu_, target);
    if (!data || !commands || !texture) {
        return Error(ErrorCode::Unavailable, "there is nothing to draw the user interface to");
    }
    ImGui_ImplSDLGPU3_PrepareDrawData(data, commands);
    SDL_GPUColorTargetInfo info{};
    info.texture = texture;
    info.clear_color = {0.10f, 0.11f, 0.13f, 1.0f};
    info.load_op = SDL_GPU_LOADOP_CLEAR;
    info.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &info, 1, nullptr);
    if (!pass) {
        return Error(ErrorCode::Unavailable, std::string("could not draw the user interface: ") + SDL_GetError());
    }
    ImGui_ImplSDLGPU3_RenderDrawData(data, commands, pass);
    SDL_EndGPURenderPass(pass);
    return {};
}

ImTextureID SdlGui::texture(dalmatian::TextureId id) const {
    return static_cast<ImTextureID>(reinterpret_cast<std::intptr_t>(dalmatian::interop::sdlTexture(gpu_, id)));
}

float displayScale(newfoundland::Platform& platform, newfoundland::WindowId window) {
    SDL_Window* sdlWindow = newfoundland::interop::sdlWindow(platform, window);
    if (!sdlWindow) {
        return 1.0f;
    }
    const float scale = SDL_GetWindowDisplayScale(sdlWindow);
    const float density = SDL_GetWindowPixelDensity(sdlWindow);
    return scale > 0.0f && density > 0.0f ? scale / density : 1.0f;
}

}  // namespace mutt::shepherd::ui
