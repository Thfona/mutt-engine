#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

#include "mutt/beagle/log.h"
#include "mutt/dalmatian/rendering_service.h"
#include "panels.h"

namespace mutt::shepherd::ui {
namespace {

constexpr const char* defaultSample = "The quick brown fox jumps over the lazy dog. 0123456789";

std::string clock(double seconds) {
    const int tenths = static_cast<int>(seconds * 10.0);
    return std::format("{}:{:02}.{}", tenths / 600, tenths / 10 % 60, tenths % 10);
}

}  // namespace

AssetPreview::AssetPreview(const newfoundland::Platform& platform, dalmatian::GpuDevice& gpu)
    : gpu_(gpu),
      player_(platform.hasSound() ? basset::AudioOutput::Device : basset::AudioOutput::None),
      sample_(defaultSample) {}

AssetPreview::~AssetPreview() {
    if (texture_ != dalmatian::TextureId::None) {
        gpu_.destroyTexture(texture_);
    }
}

void AssetPreview::clear() {
    player_.stop();
    playing_.clear();
    for (dalmatian::TextBlock& block : lines_) {
        block = {};
    }
}

void AssetPreview::play(Session& session, const std::string& path, double from) {
    const auto clip = session.engine().assets().load<basset::AudioClip>(path, "the editor");
    playing_ = session.notices().check(player_.play(clip, from)) ? path : std::string();
}

void AssetPreview::update(double seconds) { player_.update(seconds); }

void AssetPreview::drawSound(Session& session, const std::string& path) {
    const auto clip = session.engine().assets().load<basset::AudioClip>(path, "the editor");
    if (!clip) {
        ImGui::TextColored(Colors::error, "This file could not be loaded.");
        return;
    }
    const bool plays = isPlaying(path);
    if (ImGui::Button(plays ? "Stop###play" : "Play###play", {ImGui::GetFontSize() * 4.0f, 0})) {
        if (plays) {
            player_.stop();
        } else {
            play(session, path);
        }
    }
    ImGui::SameLine();
    auto time = static_cast<float>(plays ? player_.time() : 0.0);
    ImGui::SetNextItemWidth(-FLT_MIN);
    const std::string shown = std::format("{} of {}", clock(static_cast<double>(time)), clock(clip->duration()));
    if (ImGui::SliderFloat("##time", &time, 0.0f, static_cast<float>(clip->duration()), shown.c_str(),
                           ImGuiSliderFlags_NoInput)) {
        play(session, path, static_cast<double>(time));
    }
    ImGui::TextDisabled("%d Hz, %.1f KB in memory%s", clip->frequency(), static_cast<double>(clip->memory()) / 1024.0,
                        clip->streamed() ? ", streamed" : "");
}

void AssetPreview::drawFont(Session& session, const TextureLookup& textures, const std::string& path) {
    const auto font = session.engine().assets().load<dalmatian::Font>(path, "the editor");
    if (!font) {
        ImGui::TextColored(Colors::error, "This file could not be loaded.");
        return;
    }
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##sample", "Sample text", &sample_);
    pixelsPerPoint_ = std::max(ImGui::GetIO().DisplayFramebufferScale.x, 0.1f);
    const ImVec2 area{std::max(ImGui::GetContentRegionAvail().x, 1.0f), ImGui::GetFontSize() * 14.0f};
    const dalmatian::PixelSize size{std::max(1, static_cast<int>(area.x * pixelsPerPoint_)),
                                    std::max(1, static_cast<int>(area.y * pixelsPerPoint_))};
    if (size != size_ || texture_ == dalmatian::TextureId::None) {
        if (texture_ != dalmatian::TextureId::None) {
            gpu_.destroyTexture(std::exchange(texture_, dalmatian::TextureId::None));
        }
        size_ = size;
        if (auto created = gpu_.createTexture({.size = size, .target = true})) {
            texture_ = *created;
        }
    }
    for (dalmatian::TextBlock& block : lines_) {
        block.setText(sample_);
        block.setFont(font);
    }
    drawsFont_ = texture_ != dalmatian::TextureId::None;
    const ImVec2 low = ImGui::GetCursorScreenPos();
    ImGui::Dummy(area);
    if (const ImTextureID image = textures && drawsFont_ ? textures(texture_) : ImTextureID_Invalid;
        image != ImTextureID_Invalid) {
        ImGui::GetWindowDrawList()->AddImage(ImTextureRef(image), low, {low.x + area.x, low.y + area.y});
    }
}

Result<void> AssetPreview::render(Session& session) {
    if (!std::exchange(drawsFont_, false)) {
        return {};
    }
    auto& rendering = *session.document().world().service<dalmatian::RenderingService>();
    const Vec2 size{static_cast<float>(size_.width), static_cast<float>(size_.height)};
    list_.clear();
    float top = size.y;
    constexpr float heights[] = {16.0f, 24.0f, 40.0f};
    for (std::size_t i = 0; i < lines_.size(); ++i) {
        const float line = heights[i] * pixelsPerPoint_;
        lines_[i].setWrapWidth(size.x / line);
        const float height = lines_[i].size(rendering.fonts()).y * line;
        top -= height;
        lines_[i].add(rendering.fonts(),
                      {.key = {.creation = i}, .matrix = {{line, 0}, {0, line}, {0, std::round(top)}}, .linePixels = line},
                      list_);
        top -= line * 0.3f;
    }
    list_.sort();
    return rendering.renderer().draw(list_, {.position = size * 0.5f, .height = size.y}, {texture_, size_},
                                     Color{0.13f, 0.14f, 0.16f, 1.0f});
}

}  // namespace mutt::shepherd::ui
