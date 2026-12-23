#include "mutt/labrador/font.h"

#include <array>
#include <cstdint>

namespace mutt::labrador {
namespace {

std::uint32_t readU32(std::span<const std::byte> bytes, std::size_t offset) {
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        value = (value << 8) | std::to_integer<std::uint32_t>(bytes[offset + i]);
    }
    return value;
}

class FontLoader final : public AssetLoader<Font> {
public:
    Result<Font::Decoded> decode(std::span<const std::byte> bytes, const collie::Value&) override {
        // An sfnt header is 12 bytes and is followed by one 16-byte record per table.
        constexpr std::array<std::uint32_t, 3> signatures = {0x00010000, 0x4F54544F /* OTTO */, 0x74727565 /* true */};
        if (bytes.size() < 12) {
            return Error(ErrorCode::InvalidData, "the file is too short to be a font");
        }
        bool known = false;
        for (const std::uint32_t signature : signatures) {
            known = known || readU32(bytes, 0) == signature;
        }
        if (!known) {
            return Error(ErrorCode::InvalidData, "the file is not a TrueType or OpenType font");
        }
        const std::size_t tables = readU32(bytes, 4) >> 16;
        if (tables == 0 || bytes.size() < 12 + tables * 16) {
            return Error(ErrorCode::InvalidData, "the font is incomplete");
        }
        for (std::size_t i = 0; i < tables; ++i) {
            const std::uint64_t offset = readU32(bytes, 12 + i * 16 + 8);
            const std::uint64_t length = readU32(bytes, 12 + i * 16 + 12);
            if (offset + length > bytes.size()) {
                return Error(ErrorCode::InvalidData, "the font is incomplete");
            }
        }
        return std::vector<std::byte>(bytes.begin(), bytes.end());
    }

    Result<std::unique_ptr<Font>> finalize(Font::Decoded decoded, LoadContext&) override {
        return std::make_unique<Font>(Font{std::move(decoded)});
    }
};

}  // namespace

void registerLoaders(AssetManager& assets) {
    assets.addLoader<Font>("font", {".ttf", ".otf"}, std::make_unique<FontLoader>());
}

}  // namespace mutt::labrador
