// Opens a GPU device without a window, draws one triangle into a texture, and checks a pixel.
// Usage: mutt_gpu_smoke [d3d12|vulkan]

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>

#include "triangle.frag.h"
#include "triangle.vert.h"

namespace {

constexpr Uint32 size = 64;

[[noreturn]] void fail(const char* step) {
    std::fprintf(stderr, "%s failed: %s\n", step, SDL_GetError());
    std::exit(1);
}

template <class T>
T* check(T* object, const char* step) {
    if (!object) {
        fail(step);
    }
    return object;
}

template <std::size_t DxilSize, std::size_t SpirvSize>
SDL_GPUShader* createShader(SDL_GPUDevice* device, SDL_GPUShaderStage stage, const unsigned char (&dxil)[DxilSize],
                            const unsigned char (&spirv)[SpirvSize], Uint32 uniformBuffers) {
    const bool useDxil = (SDL_GetGPUShaderFormats(device) & SDL_GPU_SHADERFORMAT_DXIL) != 0;
    SDL_GPUShaderCreateInfo info{};
    info.code = useDxil ? dxil : spirv;
    info.code_size = useDxil ? DxilSize : SpirvSize;
    info.format = useDxil ? SDL_GPU_SHADERFORMAT_DXIL : SDL_GPU_SHADERFORMAT_SPIRV;
    info.entrypoint = "main";
    info.stage = stage;
    info.num_uniform_buffers = uniformBuffers;
    return check(SDL_CreateGPUShader(device, &info), "Creating a shader");
}

}  // namespace

int main(int argc, char** argv) {
    namespace vert = mutt::shaders::triangle_vert;
    namespace frag = mutt::shaders::triangle_frag;

    // The offscreen driver is used when there is no display, as in CI.
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
        if (!SDL_Init(SDL_INIT_VIDEO)) {
            fail("SDL_Init");
        }
    }
    const char* backend = argc > 1 ? (SDL_strcmp(argv[1], "d3d12") == 0 ? "direct3d12" : argv[1]) : nullptr;
    SDL_GPUDevice* device = check(
        SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_DXIL | SDL_GPU_SHADERFORMAT_SPIRV, false, backend), "Opening a GPU");
    const SDL_PropertiesID properties = SDL_GetGPUDeviceProperties(device);
    std::printf("Backend: %s\nAdapter: %s\n", SDL_GetGPUDeviceDriver(device),
                SDL_GetStringProperty(properties, SDL_PROP_GPU_DEVICE_NAME_STRING, "unknown"));

    SDL_GPUColorTargetDescription targetDescription{};
    targetDescription.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    SDL_GPUGraphicsPipelineCreateInfo pipelineInfo{};
    pipelineInfo.vertex_shader =
        createShader(device, SDL_GPU_SHADERSTAGE_VERTEX, vert::dxil, vert::spirv, vert::uniformBuffers);
    pipelineInfo.fragment_shader =
        createShader(device, SDL_GPU_SHADERSTAGE_FRAGMENT, frag::dxil, frag::spirv, frag::uniformBuffers);
    pipelineInfo.target_info.color_target_descriptions = &targetDescription;
    pipelineInfo.target_info.num_color_targets = 1;
    SDL_GPUGraphicsPipeline* pipeline =
        check(SDL_CreateGPUGraphicsPipeline(device, &pipelineInfo), "Creating a pipeline");

    SDL_GPUTextureCreateInfo textureInfo{};
    textureInfo.format = targetDescription.format;
    textureInfo.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    textureInfo.width = textureInfo.height = size;
    textureInfo.layer_count_or_depth = textureInfo.num_levels = 1;
    SDL_GPUTexture* texture = check(SDL_CreateGPUTexture(device, &textureInfo), "Creating a texture");

    SDL_GPUTransferBufferCreateInfo transferInfo{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, size * size * 4, 0};
    SDL_GPUTransferBuffer* transfer =
        check(SDL_CreateGPUTransferBuffer(device, &transferInfo), "Creating a transfer buffer");

    SDL_GPUCommandBuffer* commands = check(SDL_AcquireGPUCommandBuffer(device), "Acquiring a command buffer");
    SDL_GPUColorTargetInfo target{};
    target.texture = texture;
    target.load_op = SDL_GPU_LOADOP_CLEAR;
    target.store_op = SDL_GPU_STOREOP_STORE;
    const float color[4] = {1.0f, 0.5f, 0.0f, 1.0f};
    SDL_PushGPUFragmentUniformData(commands, 0, color, sizeof(color));
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &target, 1, nullptr);
    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    SDL_EndGPURenderPass(pass);

    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
    SDL_GPUTextureRegion source{};
    source.texture = texture;
    source.w = source.h = size;
    source.d = 1;
    SDL_GPUTextureTransferInfo destination{};
    destination.transfer_buffer = transfer;
    SDL_DownloadFromGPUTexture(copy, &source, &destination);
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence* fence = check(SDL_SubmitGPUCommandBufferAndAcquireFence(commands), "Submitting");
    SDL_WaitForGPUFences(device, true, &fence, 1);
    SDL_ReleaseGPUFence(device, fence);

    const auto* pixels = static_cast<const Uint8*>(SDL_MapGPUTransferBuffer(device, transfer, false));
    const Uint8* pixel = check(pixels, "Reading the result") + (size / 2 * size + size / 2) * 4;
    std::printf("Centre pixel: %d %d %d %d\n", pixel[0], pixel[1], pixel[2], pixel[3]);
    const bool ok = pixel[0] == 255 && std::abs(pixel[1] - 128) <= 1 && pixel[2] == 0 && pixel[3] == 255;
    SDL_UnmapGPUTransferBuffer(device, transfer);

    SDL_ReleaseGPUTransferBuffer(device, transfer);
    SDL_ReleaseGPUTexture(device, texture);
    SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
    SDL_ReleaseGPUShader(device, pipelineInfo.vertex_shader);
    SDL_ReleaseGPUShader(device, pipelineInfo.fragment_shader);
    SDL_DestroyGPUDevice(device);
    SDL_Quit();
    if (!ok) {
        std::fprintf(stderr, "The pixel should be 255 128 0 255\n");
    }
    return ok ? 0 : 1;
}
