#pragma once

#include <memory>
#include <string>
#include <vector>

#include "mutt/basenji/math.h"
#include "mutt/dalmatian/texture.h"
#include "mutt/labrador/asset_manager.h"

namespace mutt::poodle {

// Parts of one image, shown one after another. See docs/specs/poodle.md §1.
class Clip {
public:
    static constexpr const char* assetTypeName = "AnimationClip";
    struct Frame {
        Rect region;        // in pixels from the top left of the image
        double end = 0.0;   // seconds from the start of the clip
        std::string event{};  // sent when the frame begins. Empty for none
    };
    struct Decoded {
        collie::AssetReference texture;
        bool loop = false;
        std::vector<Frame> frames;  // at least one
    };

    Clip(Decoded data, labrador::AssetRef<dalmatian::Texture> texture)
        : data_(std::move(data)), texture_(std::move(texture)) {}

    const labrador::AssetRef<dalmatian::Texture>& texture() const { return texture_; }
    bool loop() const { return data_.loop; }
    const std::vector<Frame>& frames() const { return data_.frames; }
    double duration() const { return data_.frames.back().end; }
    // The last frame from the end of the clip on.
    const Frame& frameAt(double time) const;
    labrador::AssetMemory memoryUse() const { return {.main = data_.frames.capacity() * sizeof(Frame)}; }

private:
    Decoded data_;
    labrador::AssetRef<dalmatian::Texture> texture_;
};

// Reads .anim files.
class ClipLoader final : public labrador::AssetLoader<Clip> {
public:
    Result<Clip::Decoded> decode(std::span<const std::byte> bytes, const collie::Value& settings) override;
    labrador::AssetReferences references(const Clip::Decoded& decoded) const override {
        return {.assets = {decoded.texture}};
    }
    Result<std::unique_ptr<Clip>> finalize(Clip::Decoded decoded, labrador::LoadContext& context) override;
};

}  // namespace mutt::poodle
