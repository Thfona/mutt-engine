#include "mutt/dalmatian/font.h"

#include <array>
#include <atomic>
#include <cmath>
#include <utility>

#include "font_library.h"
#include "mutt/collie/serialize.h"

namespace mutt::dalmatian {
namespace {

std::uint64_t nextId() {
    static std::atomic<std::uint64_t> last = 0;
    return ++last;
}

std::uint32_t readU32(std::span<const std::byte> bytes, std::size_t offset) {
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        value = (value << 8) | std::to_integer<std::uint32_t>(bytes[offset + i]);
    }
    return value;
}

Result<void> checkHeader(std::span<const std::byte> bytes) {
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
    return {};
}

}  // namespace

Font::Font(std::shared_ptr<const Bytes> bytes, Metrics metrics, FontSettings settings)
    : bytes_(std::move(bytes)), metrics_(metrics), settings_(std::move(settings)), id_(nextId()) {}

Result<Font::Decoded> FontLoader::decode(std::span<const std::byte> bytes, const collie::Value& settings) {
    MUTT_TRY(checkHeader(bytes));
    Font::Decoded decoded;
    // Other assets cannot be loaded here, so the fallbacks are only noted.
    collie::Value rest = settings;
    if (collie::Object* object = rest.asObject()) {
        if (const collie::Value* fallbacks = object->find("fallbacks"); fallbacks && !fallbacks->isNull()) {
            const collie::Array* list = fallbacks->asArray();
            if (!list) {
                return Error(ErrorCode::InvalidData, "font settings: fallbacks must be a list");
            }
            for (const collie::Value& item : *list) {
                if (!item.isNull()) {
                    MUTT_TRY_ASSIGN(auto reference, collie::readAssetReference(item));
                    decoded.fallbacks.push_back(std::move(reference));
                }
            }
        }
        object->erase("fallbacks");
    }
    MUTT_TRY_ASSIGN(decoded.settings, collie::readStruct<FontSettings>(registry_, rest, "font settings"));
    const float size = decoded.settings.pixelSize;
    if (!(size == 0.0f || (size >= 1.0f && size <= 512.0f))) {
        return Error(ErrorCode::InvalidData, "font settings: pixelSize must be 0, or from 1 to 512");
    }
    decoded.bytes = std::make_shared<const Font::Bytes>(bytes.begin(), bytes.end());
    return decoded;
}

Result<std::unique_ptr<Font>> FontLoader::finalize(Font::Decoded decoded, labrador::LoadContext& context) {
    MUTT_TRY_ASSIGN(const Font::Metrics metrics, library_->measure(*decoded.bytes));
    for (const collie::AssetReference& reference : decoded.fallbacks) {
        decoded.settings.fallbacks.push_back(context.load<Font>(reference));
    }
    return std::make_unique<Font>(std::move(decoded.bytes), metrics, std::move(decoded.settings));
}

}  // namespace mutt::dalmatian
