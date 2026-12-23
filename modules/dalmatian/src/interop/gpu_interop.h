#pragma once

// Not a public header. Only Shepherd may include it, to draw its panels (docs/specs/mutt.md §1.3).

#include <SDL3/SDL_gpu.h>

#include "mutt/dalmatian/gpu_device.h"

namespace mutt::dalmatian::interop {

// Everything is empty if the device is not the SDL one.
SDL_GPUDevice* sdlDevice(GpuDevice& gpu);
SDL_GPUTexture* sdlTexture(GpuDevice& gpu, TextureId texture);
// Between beginFrame and endFrame only. The commands must not be submitted by the caller.
SDL_GPUCommandBuffer* sdlCommands(GpuDevice& gpu);
// TextureId::None is the window.
SDL_GPUTexture* sdlTarget(GpuDevice& gpu, const RenderTarget& target);
SDL_GPUTextureFormat sdlFormat(TextureFormat format);

}  // namespace mutt::dalmatian::interop
