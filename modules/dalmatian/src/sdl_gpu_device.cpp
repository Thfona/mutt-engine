#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <map>
#include <tuple>
#include <unordered_map>

#include "interop/gpu_interop.h"
#include "sdl_interop.h"
#include "mutt/basenji/assert.h"
#include "mutt/beagle/log.h"
#include "mutt/dalmatian/gpu_device.h"

namespace mutt::dalmatian {
namespace {

using newfoundland::Platform;
using newfoundland::WindowId;

Error sdlError(const char* what) { return Error(ErrorCode::Unavailable, std::string(what) + ": " + SDL_GetError()); }

SDL_GPUTextureFormat toSdl(TextureFormat format) {
    switch (format) {
        case TextureFormat::Rgba8: return SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        case TextureFormat::Bgra8: return SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
        case TextureFormat::Rgba16Float: return SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    }
    return SDL_GPU_TEXTUREFORMAT_INVALID;
}

SDL_GPUVertexElementFormat toSdl(VertexFormat format) {
    switch (format) {
        case VertexFormat::Float2: return SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
        case VertexFormat::Float4: return SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
        case VertexFormat::Color8: return SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM;
    }
    return SDL_GPU_VERTEXELEMENTFORMAT_INVALID;
}

class SdlGpuDevice final : public GpuDevice {
public:
    SdlGpuDevice() = default;
    ~SdlGpuDevice() override {
        if (device_) {
            SDL_WaitForGPUIdle(device_);
            for (const auto& [id, texture] : textures_) {
                SDL_ReleaseGPUTexture(device_, texture.texture);
            }
            while (!programs_.empty()) {
                destroyProgram(programs_.begin()->first);
            }
            for (const auto& [key, sampler] : samplers_) {
                SDL_ReleaseGPUSampler(device_, sampler);
            }
            SDL_ReleaseGPUBuffer(device_, vertices_);
            SDL_ReleaseGPUTransferBuffer(device_, transfer_);
            if (claimed_) {
                SDL_ReleaseWindowFromGPUDevice(device_, window_);
            }
            SDL_DestroyGPUDevice(device_);
        }
        if (ownsVideo_) {
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
        }
    }

    Result<void> open(Platform* platform, WindowId window, const GpuOptions& options) {
        if (!platform) {
            // The GPU needs SDL's video part, but not a display.
            if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
                SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
                if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
                    return sdlError("could not start SDL");
                }
            }
            ownsVideo_ = true;
        }
        if (!options.backend.empty() && options.backend != "d3d12" && options.backend != "vulkan") {
            return Error(ErrorCode::InvalidArgument,
                         "unknown GPU backend \"" + options.backend + "\", expected d3d12 or vulkan");
        }
        const char* backend = options.backend.empty()     ? nullptr
                              : options.backend == "d3d12" ? "direct3d12"
                                                           : options.backend.c_str();
        device_ = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_DXIL | SDL_GPU_SHADERFORMAT_SPIRV, options.validate, backend);
        if (!device_) {
            return sdlError("no usable GPU");
        }
        if (!platform) {
            return {};
        }

        platform_ = platform;
        windowId_ = window;
        window_ = newfoundland::interop::sdlWindow(*platform, window);
        if (!window_) {
            return Error(ErrorCode::InvalidArgument, "the window does not exist");
        }
        if (!SDL_ClaimWindowForGPUDevice(device_, window_)) {
            return sdlError("the GPU cannot draw to the window");
        }
        claimed_ = true;
        MUTT_TRY(setVerticalSync(true));
        if (!options.verticalSync) {
            if (const auto off = setVerticalSync(false); !off) {
                MUTT_LOG_WARN("dalmatian", "{}", off.error().text());
            }
        }
        return {};
    }

    Result<void> setVerticalSync(bool on) override {
        MUTT_ASSERT(!commands_);
        if (!window_) {
            return Error(ErrorCode::Unavailable, "there is no window that could wait for the display");
        }
        SDL_GPUPresentMode mode = SDL_GPU_PRESENTMODE_VSYNC;
        if (!on) {
            const auto supports = [&](SDL_GPUPresentMode wanted) {
                return SDL_WindowSupportsGPUPresentMode(device_, window_, wanted);
            };
            if (supports(SDL_GPU_PRESENTMODE_IMMEDIATE)) {
                mode = SDL_GPU_PRESENTMODE_IMMEDIATE;
            } else if (supports(SDL_GPU_PRESENTMODE_MAILBOX)) {
                mode = SDL_GPU_PRESENTMODE_MAILBOX;
            } else {
                return Error(ErrorCode::Unavailable, "vertical sync cannot be turned off on this system");
            }
        }
        // SDR does not convert colours, because they stay in sRGB (DEC-067).
        if (!SDL_SetGPUSwapchainParameters(device_, window_, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, mode)) {
            return sdlError("could not set up the window for drawing");
        }
        verticalSync_ = on;
        return {};
    }
    bool verticalSync() const override { return verticalSync_; }

    Result<TextureId> createTexture(const TextureDesc& desc) override {
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = toSdl(desc.format);
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | (desc.target ? SDL_GPU_TEXTUREUSAGE_COLOR_TARGET : 0u);
        info.width = static_cast<Uint32>(desc.size.width);
        info.height = static_cast<Uint32>(desc.size.height);
        info.layer_count_or_depth = 1;
        info.num_levels = 1;
        if (desc.size.width <= 0 || desc.size.height <= 0) {
            return Error(ErrorCode::InvalidArgument, "a texture needs a size");
        }
        SDL_GPUTexture* texture = SDL_CreateGPUTexture(device_, &info);
        if (!texture) {
            return sdlError("could not create a texture");
        }
        const auto id = static_cast<TextureId>(nextId_++);
        textures_[id] = {texture, desc};
        return id;
    }

    Result<void> updateTexture(TextureId texture, int x, int y, PixelSize size,
                               std::span<const std::byte> pixels) override {
        const Texture& target = textures_.at(texture);
        const auto expected = static_cast<std::size_t>(size.width) * static_cast<std::size_t>(size.height) *
                              static_cast<std::size_t>(bytesPerPixel(target.desc.format));
        MUTT_ASSERT(pixels.size() == expected);
        SDL_GPUTransferBufferCreateInfo info{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, static_cast<Uint32>(expected), 0};
        SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(device_, &info);
        if (!transfer) {
            return sdlError("could not create a transfer buffer");
        }
        void* memory = SDL_MapGPUTransferBuffer(device_, transfer, false);
        SDL_GPUCommandBuffer* commands = memory ? SDL_AcquireGPUCommandBuffer(device_) : nullptr;
        if (!commands) {
            SDL_ReleaseGPUTransferBuffer(device_, transfer);
            return sdlError("could not upload a texture");
        }
        std::memcpy(memory, pixels.data(), pixels.size());
        SDL_UnmapGPUTransferBuffer(device_, transfer);
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
        SDL_GPUTextureTransferInfo source{};
        source.transfer_buffer = transfer;
        SDL_GPUTextureRegion region{};
        region.texture = target.texture;
        region.x = static_cast<Uint32>(x);
        region.y = static_cast<Uint32>(y);
        region.w = static_cast<Uint32>(size.width);
        region.h = static_cast<Uint32>(size.height);
        region.d = 1;
        SDL_UploadToGPUTexture(copy, &source, &region, false);
        SDL_EndGPUCopyPass(copy);
        const bool submitted = SDL_SubmitGPUCommandBuffer(commands);
        SDL_ReleaseGPUTransferBuffer(device_, transfer);
        return submitted ? Result<void>() : sdlError("could not upload a texture");
    }

    Result<void> copyTexture(TextureId from, int x, int y, PixelSize size, TextureId to) override {
        SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device_);
        if (!commands) {
            return sdlError("could not copy a texture");
        }
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
        SDL_GPUTextureLocation source{};
        source.texture = textures_.at(from).texture;
        source.x = static_cast<Uint32>(x);
        source.y = static_cast<Uint32>(y);
        SDL_GPUTextureLocation destination{};
        destination.texture = textures_.at(to).texture;
        SDL_CopyGPUTextureToTexture(copy, &source, &destination, static_cast<Uint32>(size.width),
                                    static_cast<Uint32>(size.height), 1, false);
        SDL_EndGPUCopyPass(copy);
        return SDL_SubmitGPUCommandBuffer(commands) ? Result<void>() : sdlError("could not copy a texture");
    }

    void destroyTexture(TextureId texture) override {
        if (const auto it = textures_.find(texture); it != textures_.end()) {
            // SDL waits until the GPU no longer uses it.
            SDL_ReleaseGPUTexture(device_, it->second.texture);
            textures_.erase(it);
        }
    }

    Result<std::vector<std::byte>> readTexture(TextureId texture) override {
        MUTT_ASSERT_MSG(!commands_, "a texture cannot be read during a frame");
        const Texture& source = textures_.at(texture);
        const auto bytes = static_cast<std::size_t>(source.desc.size.width) *
                           static_cast<std::size_t>(source.desc.size.height) *
                           static_cast<std::size_t>(bytesPerPixel(source.desc.format));
        SDL_GPUTransferBufferCreateInfo info{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, static_cast<Uint32>(bytes), 0};
        SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(device_, &info);
        SDL_GPUCommandBuffer* commands = transfer ? SDL_AcquireGPUCommandBuffer(device_) : nullptr;
        if (!commands) {
            SDL_ReleaseGPUTransferBuffer(device_, transfer);
            return sdlError("could not read a texture");
        }
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
        SDL_GPUTextureRegion region{};
        region.texture = source.texture;
        region.w = static_cast<Uint32>(source.desc.size.width);
        region.h = static_cast<Uint32>(source.desc.size.height);
        region.d = 1;
        SDL_GPUTextureTransferInfo destination{};
        destination.transfer_buffer = transfer;
        SDL_DownloadFromGPUTexture(copy, &region, &destination);
        SDL_EndGPUCopyPass(copy);
        std::vector<std::byte> pixels(bytes);
        bool ok = false;
        if (SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands)) {
            ok = SDL_WaitForGPUFences(device_, true, &fence, 1);
            SDL_ReleaseGPUFence(device_, fence);
            const void* memory = ok ? SDL_MapGPUTransferBuffer(device_, transfer, false) : nullptr;
            ok = memory != nullptr;
            if (memory) {
                std::memcpy(pixels.data(), memory, bytes);
                SDL_UnmapGPUTransferBuffer(device_, transfer);
            }
        }
        SDL_ReleaseGPUTransferBuffer(device_, transfer);
        return ok ? Result<std::vector<std::byte>>(std::move(pixels)) : sdlError("could not read a texture");
    }

    Result<ProgramId> createProgram(const ProgramDesc& desc) override {
        Program program;
        program.desc = desc;
        // The code is only needed now, and its memory belongs to the caller.
        program.desc.vertex.dxil = program.desc.vertex.spirv = {};
        program.desc.fragment.dxil = program.desc.fragment.spirv = {};
        program.vertex = createShader(desc.vertex, SDL_GPU_SHADERSTAGE_VERTEX);
        program.fragment = createShader(desc.fragment, SDL_GPU_SHADERSTAGE_FRAGMENT);
        if (!program.vertex || !program.fragment) {
            Error error = sdlError("could not create a shader");
            SDL_ReleaseGPUShader(device_, program.vertex);
            SDL_ReleaseGPUShader(device_, program.fragment);
            return error;
        }
        const auto id = static_cast<ProgramId>(nextId_++);
        programs_[id] = std::move(program);
        return id;
    }

    void destroyProgram(ProgramId program) override {
        const auto it = programs_.find(program);
        if (it == programs_.end()) {
            return;
        }
        std::erase_if(pipelines_, [&](const auto& entry) {
            if (std::get<0>(entry.first) != program) {
                return false;
            }
            SDL_ReleaseGPUGraphicsPipeline(device_, entry.second);
            return true;
        });
        SDL_ReleaseGPUShader(device_, it->second.vertex);
        SDL_ReleaseGPUShader(device_, it->second.fragment);
        programs_.erase(it);
    }

    Result<std::optional<RenderTarget>> beginFrame() override {
        MUTT_ASSERT(!commands_);
        commands_ = SDL_AcquireGPUCommandBuffer(device_);
        if (!commands_) {
            return sdlError("could not start a frame");
        }
        swapchain_ = nullptr;
        if (!window_) {
            return std::optional<RenderTarget>();
        }
        Uint32 width = 0;
        Uint32 height = 0;
        if (!SDL_WaitAndAcquireGPUSwapchainTexture(commands_, window_, &swapchain_, &width, &height)) {
            Error error = sdlError("could not draw to the window");
            SDL_CancelGPUCommandBuffer(commands_);
            commands_ = nullptr;
            return error;
        }
        if (!swapchain_) {
            return std::optional<RenderTarget>();
        }
        const bool bgra =
            SDL_GetGPUSwapchainTextureFormat(device_, window_) == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
        return std::optional(RenderTarget{TextureId::None, {static_cast<int>(width), static_cast<int>(height)},
                                          bgra ? TextureFormat::Bgra8 : TextureFormat::Rgba8});
    }

    Result<void> submit(const Pass& pass) override {
        MUTT_ASSERT(commands_);
        SDL_GPUTexture* target =
            pass.target.texture == TextureId::None ? swapchain_ : textures_.at(pass.target.texture).texture;
        MUTT_ASSERT_MSG(target, "there is no window to draw to in this frame");
        if (!pass.vertices.empty()) {
            MUTT_TRY(uploadVertices(pass.vertices));
        }
        // Pipelines are created before the pass begins, so that an error leaves nothing half done.
        std::vector<SDL_GPUGraphicsPipeline*>& pipelines = passPipelines_;
        pipelines.clear();
        for (const DrawCall& draw : pass.draws) {
            MUTT_TRY_ASSIGN(SDL_GPUGraphicsPipeline * pipeline, pipelineFor(draw, pass.target.format));
            pipelines.push_back(pipeline);
        }

        SDL_GPUColorTargetInfo color{};
        color.texture = target;
        color.load_op = pass.clear ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
        color.store_op = SDL_GPU_STOREOP_STORE;
        if (pass.clear) {
            color.clear_color = {pass.clear->r * pass.clear->a, pass.clear->g * pass.clear->a,
                                 pass.clear->b * pass.clear->a, pass.clear->a};
        }
        if (!pass.uniforms.empty()) {
            SDL_PushGPUVertexUniformData(commands_, 0, pass.uniforms.data(), static_cast<Uint32>(pass.uniforms.size()));
        }
        if (!pass.frame.empty()) {
            SDL_PushGPUFragmentUniformData(commands_, 0, pass.frame.data(), static_cast<Uint32>(pass.frame.size()));
        }
        SDL_GPURenderPass* render = SDL_BeginGPURenderPass(commands_, &color, 1, nullptr);
        if (!render) {
            return sdlError("could not start drawing");
        }
        const SDL_GPUViewport viewport{static_cast<float>(pass.target.left), static_cast<float>(pass.target.top),
                                       static_cast<float>(pass.target.size.width),
                                       static_cast<float>(pass.target.size.height), 0.0f, 1.0f};
        SDL_SetGPUViewport(render, &viewport);
        SDL_GPUGraphicsPipeline* bound = nullptr;
        for (std::size_t i = 0; i < pass.draws.size(); ++i) {
            const DrawCall& draw = pass.draws[i];
            const Program& program = programs_.at(draw.program);
            if (pipelines[i] != bound) {
                bound = pipelines[i];
                SDL_BindGPUGraphicsPipeline(render, bound);
                const SDL_GPUBufferBinding buffer{vertices_, 0};
                SDL_BindGPUVertexBuffers(render, 0, &buffer, 1);
            }
            if (draw.texture != TextureId::None) {
                const SDL_GPUTextureSamplerBinding binding{textures_.at(draw.texture).texture,
                                                           samplerFor(draw.filter, draw.wrap)};
                SDL_BindGPUFragmentSamplers(render, 0, &binding, 1);
            }
            if (draw.light != TextureId::None) {
                const SDL_GPUTextureSamplerBinding binding{textures_.at(draw.light).texture,
                                                           samplerFor(Filter::Linear, Wrap::Clamp)};
                SDL_BindGPUFragmentSamplers(render, 1, &binding, 1);
            }
            if (draw.use) {
                bindUse(render, *draw.use, draw.light != TextureId::None ? 2 : 1);
            }
            if (program.desc.perInstance) {
                SDL_DrawGPUPrimitives(render, 4, draw.count, 0, draw.first);
            } else {
                SDL_DrawGPUPrimitives(render, draw.count, 1, draw.first, 0);
            }
        }
        SDL_EndGPURenderPass(render);
        return {};
    }

    Result<void> endFrame() override {
        MUTT_ASSERT(commands_);
        const bool submitted = SDL_SubmitGPUCommandBuffer(commands_);
        commands_ = nullptr;
        swapchain_ = nullptr;
        return submitted ? Result<void>() : sdlError("could not finish a frame");
    }

    PixelSize windowSize() const override { return platform_ ? platform_->windowSize(windowId_) : PixelSize{}; }

    SDL_GPUDevice* device() const { return device_; }
    SDL_GPUCommandBuffer* commands() const { return commands_; }
    SDL_GPUTexture* texture(TextureId id) const {
        const auto it = textures_.find(id);
        return it != textures_.end() ? it->second.texture : nullptr;
    }
    SDL_GPUTexture* target(TextureId id) const { return id == TextureId::None ? swapchain_ : texture(id); }

    std::string description() const override {
        const SDL_PropertiesID properties = SDL_GetGPUDeviceProperties(device_);
        return std::string(SDL_GetStringProperty(properties, SDL_PROP_GPU_DEVICE_NAME_STRING, "unknown adapter")) +
               " with " + SDL_GetGPUDeviceDriver(device_);
    }

private:
    struct Texture {
        SDL_GPUTexture* texture = nullptr;
        TextureDesc desc{};
    };
    struct Program {
        ProgramDesc desc{};
        SDL_GPUShader* vertex = nullptr;
        SDL_GPUShader* fragment = nullptr;
    };
    using PipelineKey = std::tuple<ProgramId, Blend, TextureFormat>;

    SDL_GPUShader* createShader(const ShaderCode& code, SDL_GPUShaderStage stage) {
        const bool dxil = (SDL_GetGPUShaderFormats(device_) & SDL_GPU_SHADERFORMAT_DXIL) != 0;
        const std::span<const std::byte> bytes = dxil ? code.dxil : code.spirv;
        SDL_GPUShaderCreateInfo info{};
        info.code = reinterpret_cast<const Uint8*>(bytes.data());
        info.code_size = bytes.size();
        info.format = dxil ? SDL_GPU_SHADERFORMAT_DXIL : SDL_GPU_SHADERFORMAT_SPIRV;
        info.entrypoint = "main";
        info.stage = stage;
        info.num_samplers = code.samplers;
        info.num_storage_textures = code.storageTextures;
        info.num_storage_buffers = code.storageBuffers;
        info.num_uniform_buffers = code.uniformBuffers;
        return SDL_CreateGPUShader(device_, &info);
    }

    // The format of the target is part of a pipeline, so each program has one for every combination in use.
    Result<SDL_GPUGraphicsPipeline*> pipelineFor(const DrawCall& draw, TextureFormat format) {
        const PipelineKey key{draw.program, draw.blend, format};
        if (const auto it = pipelines_.find(key); it != pipelines_.end()) {
            return it->second;
        }
        const Program& program = programs_.at(draw.program);
        SDL_GPUColorTargetDescription target{};
        target.format = toSdl(format);
        if (draw.blend != Blend::None) {
            target.blend_state.enable_blend = true;
            target.blend_state.src_color_blendfactor = target.blend_state.src_alpha_blendfactor =
                SDL_GPU_BLENDFACTOR_ONE;
            target.blend_state.dst_color_blendfactor = target.blend_state.dst_alpha_blendfactor =
                draw.blend == Blend::Add ? SDL_GPU_BLENDFACTOR_ONE : SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
            target.blend_state.color_blend_op = target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        }
        std::vector<SDL_GPUVertexAttribute> attributes;
        for (const VertexAttribute& attribute : program.desc.attributes) {
            attributes.push_back(
                {static_cast<Uint32>(attributes.size()), 0, toSdl(attribute.format), attribute.offset});
        }
        const SDL_GPUVertexBufferDescription buffer{
            0, program.desc.stride,
            program.desc.perInstance ? SDL_GPU_VERTEXINPUTRATE_INSTANCE : SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = program.vertex;
        info.fragment_shader = program.fragment;
        info.vertex_input_state = {&buffer, 1, attributes.data(), static_cast<Uint32>(attributes.size())};
        info.primitive_type = program.desc.topology == Topology::Lines ? SDL_GPU_PRIMITIVETYPE_LINELIST
                                                                       : SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP;
        info.target_info.color_target_descriptions = &target;
        info.target_info.num_color_targets = 1;
        SDL_GPUGraphicsPipeline* pipeline = SDL_CreateGPUGraphicsPipeline(device_, &info);
        if (!pipeline) {
            return sdlError("could not create a pipeline");
        }
        pipelines_[key] = pipeline;
        return pipeline;
    }

    SDL_GPUSampler* samplerFor(Filter filter, Wrap wrap) {
        SDL_GPUSampler*& sampler = samplers_[{filter, wrap}];
        if (!sampler) {
            SDL_GPUSamplerCreateInfo info{};
            info.min_filter = info.mag_filter =
                filter == Filter::Linear ? SDL_GPU_FILTER_LINEAR : SDL_GPU_FILTER_NEAREST;
            info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
            info.address_mode_u = info.address_mode_v = info.address_mode_w =
                wrap == Wrap::Repeat ? SDL_GPU_SAMPLERADDRESSMODE_REPEAT : SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
            sampler = SDL_CreateGPUSampler(device_, &info);
        }
        return sampler;
    }

    void bindUse(SDL_GPURenderPass* render, const ShaderUse& use, Uint32 firstTexture) {
        std::array<SDL_GPUTextureSamplerBinding, 8> bindings{};
        MUTT_ASSERT(use.textures.size() <= bindings.size());
        for (std::size_t i = 0; i < use.textures.size(); ++i) {
            const ShaderTexture& used = use.textures[i];
            bindings[i] = {textures_.at(used.texture).texture, samplerFor(used.filter, used.wrap)};
        }
        if (!use.textures.empty()) {
            SDL_BindGPUFragmentSamplers(render, firstTexture, bindings.data(),
                                        static_cast<Uint32>(use.textures.size()));
        }
        if (!use.values.empty()) {
            SDL_PushGPUFragmentUniformData(commands_, 1, use.values.data(), static_cast<Uint32>(use.values.size()));
        }
    }

    Result<void> uploadVertices(std::span<const std::byte> data) {
        if (data.size() > capacity_) {
            SDL_ReleaseGPUBuffer(device_, vertices_);
            SDL_ReleaseGPUTransferBuffer(device_, transfer_);
            capacity_ = std::max<std::size_t>(data.size() * 2, 64 * 1024);
            const SDL_GPUBufferCreateInfo buffer{SDL_GPU_BUFFERUSAGE_VERTEX, static_cast<Uint32>(capacity_), 0};
            const SDL_GPUTransferBufferCreateInfo transfer{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
                                                           static_cast<Uint32>(capacity_), 0};
            vertices_ = SDL_CreateGPUBuffer(device_, &buffer);
            transfer_ = SDL_CreateGPUTransferBuffer(device_, &transfer);
            if (!vertices_ || !transfer_) {
                capacity_ = 0;
                return sdlError("could not create a vertex buffer");
            }
        }
        // Cycling gives the GPU a fresh buffer if it still reads the old one.
        void* memory = SDL_MapGPUTransferBuffer(device_, transfer_, true);
        if (!memory) {
            return sdlError("could not upload vertices");
        }
        std::memcpy(memory, data.data(), data.size());
        SDL_UnmapGPUTransferBuffer(device_, transfer_);
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands_);
        const SDL_GPUTransferBufferLocation source{transfer_, 0};
        const SDL_GPUBufferRegion region{vertices_, 0, static_cast<Uint32>(data.size())};
        SDL_UploadToGPUBuffer(copy, &source, &region, true);
        SDL_EndGPUCopyPass(copy);
        return {};
    }

    SDL_GPUDevice* device_ = nullptr;
    Platform* platform_ = nullptr;
    WindowId windowId_ = WindowId::None;
    SDL_Window* window_ = nullptr;
    bool claimed_ = false;
    bool ownsVideo_ = false;
    bool verticalSync_ = false;

    std::uint32_t nextId_ = 1;
    std::unordered_map<TextureId, Texture> textures_;
    std::unordered_map<ProgramId, Program> programs_;
    std::vector<SDL_GPUGraphicsPipeline*> passPipelines_;  // only used in submit
    std::map<PipelineKey, SDL_GPUGraphicsPipeline*> pipelines_;
    std::map<std::pair<Filter, Wrap>, SDL_GPUSampler*> samplers_;
    SDL_GPUBuffer* vertices_ = nullptr;
    SDL_GPUTransferBuffer* transfer_ = nullptr;
    std::size_t capacity_ = 0;

    SDL_GPUCommandBuffer* commands_ = nullptr;
    SDL_GPUTexture* swapchain_ = nullptr;
};

Result<std::unique_ptr<GpuDevice>> open(Platform* platform, WindowId window, const GpuOptions& options) {
    MUTT_ASSERT_MAIN_THREAD();
    auto device = std::make_unique<SdlGpuDevice>();
    MUTT_TRY(device->open(platform, window, options));
    MUTT_LOG_INFO("dalmatian", "drawing on {}", device->description());
    return std::unique_ptr<GpuDevice>(std::move(device));
}

}  // namespace

SDL_GPUDevice* interop::sdlDevice(GpuDevice& gpu) {
    const auto* device = dynamic_cast<SdlGpuDevice*>(&gpu);
    return device ? device->device() : nullptr;
}

SDL_GPUTexture* interop::sdlTexture(GpuDevice& gpu, TextureId texture) {
    const auto* device = dynamic_cast<SdlGpuDevice*>(&gpu);
    return device ? device->texture(texture) : nullptr;
}

SDL_GPUCommandBuffer* interop::sdlCommands(GpuDevice& gpu) {
    const auto* device = dynamic_cast<SdlGpuDevice*>(&gpu);
    return device ? device->commands() : nullptr;
}

SDL_GPUTexture* interop::sdlTarget(GpuDevice& gpu, const RenderTarget& target) {
    const auto* device = dynamic_cast<SdlGpuDevice*>(&gpu);
    return device ? device->target(target.texture) : nullptr;
}

SDL_GPUTextureFormat interop::sdlFormat(TextureFormat format) { return toSdl(format); }

Result<std::unique_ptr<GpuDevice>> createGpuDevice(Platform& platform, WindowId window, const GpuOptions& options) {
    return open(&platform, window, options);
}

Result<std::unique_ptr<GpuDevice>> createOffscreenGpuDevice(const GpuOptions& options) {
    return open(nullptr, WindowId::None, options);
}

}  // namespace mutt::dalmatian
