#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "mutt/dalmatian/gpu_device.h"
#include "mutt/labrador/asset_manager.h"

namespace mutt::dalmatian {

class Font;
// Hides the library that reads fonts.
class FontLibrary;

// The settings in the .meta file of a font.
struct FontSettings {
    // Tried in this order for characters that the font lacks.
    std::vector<labrador::AssetRef<Font>> fallbacks{};
    // 0 draws sharp text at any scale. Otherwise text is drawn at this size and then scaled.
    float pixelSize = 0.0f;
    Filter filter = Filter::Linear;
};

// A font file. TextFonts opens it at the sizes in use.
class Font {
public:
    static constexpr const char* assetTypeName = "Font";
    using Bytes = std::vector<std::byte>;
    struct Metrics {
        float lineHeight = 1.0f;  // for a font size of 1
        float baseline = 1.0f;    // from the top of a line, as a part of its height
    };
    struct Decoded {
        std::shared_ptr<const Bytes> bytes;
        FontSettings settings;
        std::vector<collie::AssetReference> fallbacks;
    };

    Font(std::shared_ptr<const Bytes> bytes, Metrics metrics, FontSettings settings);

    const std::shared_ptr<const Bytes>& bytes() const { return bytes_; }
    const Metrics& metrics() const { return metrics_; }
    // The file. Characters that were drawn share textures with those of other fonts, and are not included.
    labrador::AssetMemory memoryUse() const { return {.main = bytes_->size()}; }
    const FontSettings& settings() const { return settings_; }
    // No other font has the same, including other versions of the same file.
    std::uint64_t id() const { return id_; }

private:
    std::shared_ptr<const Bytes> bytes_;
    Metrics metrics_;
    FontSettings settings_;
    std::uint64_t id_;
};

// Reads TrueType and OpenType files.
class FontLoader final : public labrador::AssetLoader<Font> {
public:
    FontLoader(std::shared_ptr<FontLibrary> library, const collie::TypeRegistry& registry)
        : library_(std::move(library)), registry_(registry) {}
    Result<Font::Decoded> decode(std::span<const std::byte> bytes, const collie::Value& settings) override;
    labrador::AssetReferences references(const Font::Decoded& decoded) const override { return {decoded.fallbacks}; }
    Result<std::unique_ptr<Font>> finalize(Font::Decoded decoded, labrador::LoadContext& context) override;

private:
    std::shared_ptr<FontLibrary> library_;
    const collie::TypeRegistry& registry_;
};

}  // namespace mutt::dalmatian
