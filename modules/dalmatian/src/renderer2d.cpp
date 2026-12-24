#include "mutt/dalmatian/renderer2d.h"

#include <array>
#include <cstddef>

#include "light.frag.h"
#include "light.vert.h"
#include "line.frag.h"
#include "line.vert.h"
#include "lit.frag.h"
#include "missing.frag.h"
#include "mutt/beagle/statistics.h"
#include "silhouette.frag.h"
#include "sprite.frag.h"
#include "sprite.vert.h"
#include "sprite_program.h"

namespace mutt::dalmatian {
namespace {

struct LineVertex {
    Vec2 position;
    std::uint32_t color;
};

struct ViewUniforms {
    float rowX[4];
    float rowY[4];
};

ViewUniforms uniformsFor(const View& view, PixelSize target) {
    const Affine2 m = view.toClip(target);
    return {{m.xAxis.x, m.yAxis.x, m.translation.x, 0.0f}, {m.xAxis.y, m.yAxis.y, m.translation.y, 0.0f}};
}

template <class T>
std::span<const std::byte> bytesOf(const T& value) {
    return std::as_bytes(std::span(&value, 1));
}

#define MUTT_SHADER(name)                                                                                        \
    ShaderCode {                                                                                                 \
        std::as_bytes(std::span(shaders::name::dxil)), std::as_bytes(std::span(shaders::name::spirv)),           \
            shaders::name::samplers, shaders::name::storageTextures, shaders::name::storageBuffers,              \
            shaders::name::uniformBuffers                                                                        \
    }

}  // namespace

ProgramDesc spriteProgram(const ShaderCode& fragment) {
    return {.vertex = MUTT_SHADER(sprite_vert),
            .fragment = fragment,
            .attributes = {{VertexFormat::Float2, offsetof(SpriteInstance, xAxis)},
                           {VertexFormat::Float2, offsetof(SpriteInstance, yAxis)},
                           {VertexFormat::Float2, offsetof(SpriteInstance, position)},
                           {VertexFormat::Float4, offsetof(SpriteInstance, left)},
                           {VertexFormat::Color8, offsetof(SpriteInstance, tint)}},
            .stride = sizeof(SpriteInstance),
            .perInstance = true};
}

// --- View --------------------------------------------------------------------------------------------------------

Vec2 View::size(PixelSize target) const {
    const float ratio =
        target.height > 0 ? static_cast<float>(target.width) / static_cast<float>(target.height) : 1.0f;
    return {height * ratio, height};
}

Rect View::bounds(PixelSize target) const {
    const Vec2 whole = size(target);
    return Affine2::fromTransform(position, toRadians(rotation), {1, 1})
        .transformBounds({-whole.x * 0.5f, -whole.y * 0.5f, whole.x, whole.y});
}

Affine2 View::toClip(PixelSize target) const {
    const Vec2 whole = size(target);
    const Affine2 scale{{2.0f / whole.x, 0.0f}, {0.0f, 2.0f / whole.y}, {}};
    return scale * *Affine2::fromTransform(position, toRadians(rotation), {1, 1}).inverse();
}

Vec2 View::toWorld(Vec2 screen, PixelSize target) const {
    const Vec2 whole = size(target);
    const Vec2 local{(screen.x / static_cast<float>(std::max(target.width, 1)) - 0.5f) * whole.x,
                     (0.5f - screen.y / static_cast<float>(std::max(target.height, 1))) * whole.y};
    return position + rotated(local, toRadians(rotation));
}

Vec2 View::toScreen(Vec2 world, PixelSize target) const {
    const Vec2 whole = size(target);
    const Vec2 local = rotated(world - position, -toRadians(rotation));
    return {(local.x / whole.x + 0.5f) * static_cast<float>(target.width),
            (0.5f - local.y / whole.y) * static_cast<float>(target.height)};
}

// --- Renderer2D --------------------------------------------------------------------------------------------------

Result<std::unique_ptr<Renderer2D>> Renderer2D::create(GpuDevice& gpu) {
    std::unique_ptr<Renderer2D> renderer(new Renderer2D(gpu));
    MUTT_TRY_ASSIGN(renderer->sprites_, gpu.createProgram(spriteProgram(MUTT_SHADER(sprite_frag))));
    MUTT_TRY_ASSIGN(renderer->litSprites_, gpu.createProgram(spriteProgram(MUTT_SHADER(lit_frag))));
    MUTT_TRY_ASSIGN(renderer->silhouettes_, gpu.createProgram(spriteProgram(MUTT_SHADER(silhouette_frag))));
    MUTT_TRY_ASSIGN(renderer->missing_, gpu.createProgram(spriteProgram(MUTT_SHADER(missing_frag))));
    MUTT_TRY_ASSIGN(renderer->lines_,
                    gpu.createProgram({.vertex = MUTT_SHADER(line_vert),
                                       .fragment = MUTT_SHADER(line_frag),
                                       .attributes = {{VertexFormat::Float2, offsetof(LineVertex, position)},
                                                      {VertexFormat::Color8, offsetof(LineVertex, color)}},
                                       .stride = sizeof(LineVertex),
                                       .topology = Topology::Lines}));
    MUTT_TRY_ASSIGN(renderer->solid_,
                    gpu.createProgram({.vertex = MUTT_SHADER(line_vert),
                                       .fragment = MUTT_SHADER(line_frag),
                                       .attributes = {{VertexFormat::Float2, offsetof(LineVertex, position)},
                                                      {VertexFormat::Color8, offsetof(LineVertex, color)}},
                                       .stride = sizeof(LineVertex)}));
    MUTT_TRY_ASSIGN(renderer->lights_,
                    gpu.createProgram({.vertex = MUTT_SHADER(light_vert),
                                       .fragment = MUTT_SHADER(light_frag),
                                       .attributes = {{VertexFormat::Float2, offsetof(LightInstance, position)},
                                                      {VertexFormat::Float2, offsetof(LightInstance, radius)},
                                                      {VertexFormat::Float4, offsetof(LightInstance, color)}},
                                       .stride = sizeof(LightInstance),
                                       .perInstance = true}));
    constexpr std::uint32_t pixel = 0xFFFFFFFF;
    MUTT_TRY_ASSIGN(renderer->white_, gpu.createTexture({.size = {1, 1}}));
    MUTT_TRY(gpu.updateTexture(renderer->white_, 0, 0, {1, 1}, bytesOf(pixel)));
    return renderer;
}

Renderer2D::~Renderer2D() {
    gpu_.destroyProgram(sprites_);
    gpu_.destroyProgram(litSprites_);
    gpu_.destroyProgram(silhouettes_);
    gpu_.destroyProgram(missing_);
    gpu_.destroyProgram(lines_);
    gpu_.destroyProgram(solid_);
    gpu_.destroyProgram(lights_);
    if (white_ != TextureId::None) {
        gpu_.destroyTexture(white_);
    }
}

Result<void> Renderer2D::draw(const RenderList& list, const View& view, const RenderTarget& target,
                              std::optional<Color> clear, std::span<const TextureId> lights) {
    instances_.clear();
    draws_.clear();
    instances_.reserve(list.instances().size());
    const Material* current = nullptr;
    TextureId currentLight = TextureId::None;
    for (const RenderItem& item : list.items()) {
        const auto layer = static_cast<std::size_t>(item.key.layer);
        const TextureId light = layer < lights.size() ? lights[layer] : TextureId::None;
        // Only neighbours share a draw call, so the visible order never changes.
        if (!current || *current != item.material || currentLight != light) {
            current = &item.material;
            currentLight = light;
            const bool isOwn = current->program == ProgramId::None;
            // The shaders of games always read a light. The other programs of the engine never do.
            const TextureId used = current->use && light == TextureId::None ? white_
                                   : current->use || isOwn                  ? light
                                                                            : TextureId::None;
            const ProgramId own = light == TextureId::None ? sprites_ : litSprites_;
            draws_.push_back({.program = isOwn ? own : current->program,
                              .blend = current->blend,
                              .texture = current->texture,
                              .filter = current->filter,
                              .wrap = current->wrap,
                              .first = static_cast<std::uint32_t>(instances_.size()),
                              .light = used,
                              .use = current->use});
        }
        const auto run = list.instances().subspan(item.first, item.count);
        instances_.insert(instances_.end(), run.begin(), run.end());
        draws_.back().count += item.count;
    }
    if (draws_.empty() && !clear) {
        return {};
    }
    statistics_.drawCalls += draws_.size();
    statistics_.sprites += instances_.size();
    MUTT_STAT_COUNT("dalmatian/drawCalls", draws_.size());
    MUTT_STAT_COUNT("dalmatian/sprites", instances_.size());
    const ViewUniforms uniforms = uniformsFor(view, target.size);
    FrameValues frame = frameFor(target.size);
    frame.lightScale[0] = 1.0f / static_cast<float>(target.size.width);
    frame.lightScale[1] = 1.0f / static_cast<float>(target.size.height);
    frame.lightOffset[0] = -static_cast<float>(target.left) * frame.lightScale[0];
    frame.lightOffset[1] = -static_cast<float>(target.top) * frame.lightScale[1];
    return gpu_.submit(
        {target, clear, bytesOf(uniforms), std::as_bytes(std::span(instances_)), draws_, bytesOf(frame)});
}

Result<void> Renderer2D::drawLights(std::span<const LightInstance> lights, Color ambient, const View& view,
                                    PixelSize picture, const RenderTarget& target) {
    const DrawCall draw{.program = lights_, .blend = Blend::Add, .count = static_cast<std::uint32_t>(lights.size())};
    const std::size_t draws = lights.empty() ? 0 : 1;
    statistics_.drawCalls += draws;
    MUTT_STAT_COUNT("dalmatian/drawCalls", draws);
    MUTT_STAT_COUNT("dalmatian/lights", lights.size());
    const ViewUniforms uniforms = uniformsFor(view, picture);
    return gpu_.submit({target, ambient, bytesOf(uniforms), std::as_bytes(lights), {&draw, draws}});
}

// A view of one unit in each direction from the centre covers the whole area.
constexpr ViewUniforms wholeArea{{1, 0, 0, 0}, {0, 1, 0, 0}};

Result<void> Renderer2D::fill(const RenderTarget& target, Color outside, Color inside) {
    const std::uint32_t color = inside.toRgba8();
    const std::array<LineVertex, 4> corners{{{{-1, -1}, color}, {{1, -1}, color}, {{-1, 1}, color}, {{1, 1}, color}}};
    const DrawCall draw{.program = solid_, .blend = Blend::None, .count = 4};
    return gpu_.submit({target, outside, bytesOf(wholeArea), std::as_bytes(std::span(corners)), {&draw, 1}});
}

Renderer2D::FrameValues Renderer2D::frameFor(PixelSize target) const {
    return {static_cast<float>(target.width), static_cast<float>(target.height), static_cast<float>(time_)};
}

Result<void> Renderer2D::show(TextureId texture, Filter filter, const RenderTarget& target, Color outside) {
    return cover({.program = sprites_, .blend = Blend::None, .texture = texture, .filter = filter, .count = 1}, target,
                 outside);
}

Result<void> Renderer2D::apply(ProgramId effect, const ShaderUse& use, TextureId texture, const RenderTarget& target) {
    ++statistics_.drawCalls;
    MUTT_STAT_COUNT("dalmatian/drawCalls", 1);
    return cover({.program = effect,
                  .blend = Blend::None,
                  .texture = texture,
                  .filter = Filter::Linear,
                  .count = 1,
                  .use = &use},
                 target, std::nullopt);
}

Result<void> Renderer2D::cover(DrawCall draw, const RenderTarget& target, std::optional<Color> outside) {
    // The picture is placed by its corners and not by the viewport: the software GPU of Windows Server 2022 draws the
    // first row or column wrong if a viewport begins at an odd pixel.
    RenderTarget whole = target;
    whole.left = whole.top = 0;
    whole.size = {target.size.width + 2 * target.left, target.size.height + 2 * target.top};
    const float width = 2.0f * static_cast<float>(target.size.width) / static_cast<float>(whole.size.width);
    const float height = 2.0f * static_cast<float>(target.size.height) / static_cast<float>(whole.size.height);
    const SpriteInstance picture{
        .xAxis = {width, 0}, .yAxis = {0, height}, .position = {-width / 2.0f, -height / 2.0f}};
    const FrameValues frame = frameFor(target.size);
    return gpu_.submit({whole, outside, bytesOf(wholeArea), bytesOf(picture), {&draw, 1}, bytesOf(frame)});
}

Result<void> Renderer2D::drawLines(std::span<const beagle::DebugDraw::Line> lines, const View& view,
                                   const RenderTarget& target) {
    if (lines.empty()) {
        return {};
    }
    std::vector<LineVertex> vertices;
    vertices.reserve(lines.size() * 2);
    for (const auto& line : lines) {
        const std::uint32_t color = line.color.toRgba8();
        vertices.push_back({line.from, color});
        vertices.push_back({line.to, color});
    }
    const DrawCall draw{.program = lines_, .count = static_cast<std::uint32_t>(vertices.size())};
    ++statistics_.drawCalls;
    MUTT_STAT_COUNT("dalmatian/drawCalls", 1);
    const ViewUniforms uniforms = uniformsFor(view, target.size);
    return gpu_.submit({target, std::nullopt, bytesOf(uniforms), std::as_bytes(std::span(vertices)), {&draw, 1}});
}

}  // namespace mutt::dalmatian
