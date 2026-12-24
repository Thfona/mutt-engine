#include "mutt/dachshund/tileset.h"

#include <charconv>
#include <format>

#include "mutt/beagle/log.h"
#include "mutt/boxer/collider.h"
#include "mutt/collie/value.h"

namespace mutt::dachshund {
namespace {

constexpr int version = 1;
constexpr int largestSize = 16384;

Error invalid(std::string text) { return Error(ErrorCode::InvalidData, std::move(text)); }

Result<int> readWhole(const collie::Value& value, int smallest, std::string_view name) {
    const std::int64_t* number = value.asInt();
    if (!number || *number < smallest || *number > largestSize) {
        return invalid(std::format("{} must be a whole number from {} to {}", name, smallest, largestSize));
    }
    return static_cast<int>(*number);
}

Result<Tile> readTile(const collie::Value& value, dalmatian::PixelSize size) {
    const collie::Object* object = value.asObject();
    if (!object) {
        return invalid(std::format("expected an object, not {}", value.typeName()));
    }
    Tile tile;
    for (const auto& [name, item] : *object) {
        if (name == "oneWay") {
            const bool* oneWay = item.asBool();
            if (!oneWay) {
                return invalid("oneWay must be true or false");
            }
            tile.oneWay = *oneWay;
            continue;
        }
        if (name == "properties") {
            const collie::Object* properties = item.asObject();
            if (!properties) {
                return invalid("properties must be an object");
            }
            for (const auto& [key, property] : *properties) {
                if (!property.isNumber() && !property.asString() && !property.asBool()) {
                    return invalid(std::format("the property \"{}\" must be a number, text, true, or false", key));
                }
                tile.properties.emplace(key, property);
            }
            continue;
        }
        if (name != "collision") {
            return invalid(std::format("unknown entry \"{}\"", name));
        }
        if (const std::string* text = item.asString()) {
            if (*text != "none" && *text != "full") {
                return invalid(std::format("collision must be \"none\", \"full\", or a list of points, not \"{}\"", *text));
            }
            tile.collision = *text == "full" ? Tile::Collision::Full : Tile::Collision::None;
            continue;
        }
        const collie::Array* points = item.asArray();
        if (!points) {
            return invalid("collision must be \"none\", \"full\", or a list of points");
        }
        for (const collie::Value& point : *points) {
            const collie::Array* pair = point.asArray();
            if (!pair || pair->size() != 2 || !(*pair)[0].isNumber() || !(*pair)[1].isNumber()) {
                return invalid("each point of a collision shape must be two numbers");
            }
            const Vec2 position{static_cast<float>((*pair)[0].number()), static_cast<float>((*pair)[1].number())};
            // Written so that NaN is refused too.
            if (!(position.x >= 0 && position.y >= 0 && position.x <= static_cast<float>(size.width) &&
                  position.y <= static_cast<float>(size.height))) {
                return invalid("the points of a collision shape must be inside the tile");
            }
            tile.polygon.push_back(position);
        }
        if (!boxer::isConvex(tile.polygon)) {
            return invalid("a collision shape must have 3 to 8 points and be convex");
        }
        tile.collision = Tile::Collision::Polygon;
    }
    return tile;
}

}  // namespace

Tileset::Tileset(Decoded data, labrador::AssetRef<dalmatian::Texture> texture)
    : data_(std::move(data)), texture_(std::move(texture)) {
    if (texture_.slot() && texture_.slot()->isLoaded()) {
        const auto fit = [&](int length, int tile) {
            const int available = length - 2 * data_.margin + data_.spacing;
            return available < tile + data_.spacing ? 0 : available / (tile + data_.spacing);
        };
        columns_ = fit(texture_->size().width, data_.tileSize.width);
        count_ = columns_ * fit(texture_->size().height, data_.tileSize.height);
    }
}

const Tile& Tileset::tile(int number) const {
    static const Tile plain;
    const auto it = data_.tiles.find(number);
    return it == data_.tiles.end() ? plain : it->second;
}

Rect Tileset::region(int number) const {
    if (!count_) {
        // The whole placeholder.
        const dalmatian::Texture* image = texture_.get();
        return image ? Rect{0, 0, static_cast<float>(image->size().width), static_cast<float>(image->size().height)}
                     : Rect{};
    }
    if (number < 0 || number >= *count_) {
        return {};
    }
    const auto [width, height] = data_.tileSize;
    return {static_cast<float>(data_.margin + number % columns_ * (width + data_.spacing)),
            static_cast<float>(data_.margin + number / columns_ * (height + data_.spacing)), static_cast<float>(width),
            static_cast<float>(height)};
}

Result<Tileset::Decoded> TilesetLoader::decode(std::span<const std::byte> bytes, const collie::Value&) {
    const std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    MUTT_TRY_ASSIGN(const collie::Object file, collie::parseFile(text, "mutt.tileset", version));
    Tileset::Decoded data;

    const collie::Value* texture = file.find("texture");
    if (!texture) {
        return invalid("the tileset has no \"texture\"");
    }
    MUTT_TRY_ASSIGN(data.texture, collie::readAssetReference(*texture));

    const collie::Value* size = file.find("tileSize");
    const collie::Array* pair = size ? size->asArray() : nullptr;
    if (!pair || pair->size() != 2) {
        return invalid("tileSize must be two whole numbers");
    }
    MUTT_TRY_ASSIGN(data.tileSize.width, readWhole((*pair)[0], 1, "the width in tileSize"));
    MUTT_TRY_ASSIGN(data.tileSize.height, readWhole((*pair)[1], 1, "the height in tileSize"));
    if (const collie::Value* margin = file.find("margin")) {
        MUTT_TRY_ASSIGN(data.margin, readWhole(*margin, 0, "margin"));
    }
    if (const collie::Value* spacing = file.find("spacing")) {
        MUTT_TRY_ASSIGN(data.spacing, readWhole(*spacing, 0, "spacing"));
    }

    if (const collie::Value* tiles = file.find("tiles")) {
        const collie::Object* object = tiles->asObject();
        if (!object) {
            return invalid("tiles must be an object");
        }
        for (const auto& [name, value] : *object) {
            int number = -1;
            const auto [end, code] = std::from_chars(name.data(), name.data() + name.size(), number);
            if (code != std::errc() || end != name.data() + name.size() || number < 0) {
                return invalid(std::format("\"{}\" in tiles is not the number of a tile", name));
            }
            auto tile = readTile(value, data.tileSize);
            if (!tile) {
                return std::move(tile).error().withContext(std::format("tile {}", number));
            }
            data.tiles[number] = std::move(tile).value();
        }
    }
    return data;
}

Result<std::unique_ptr<Tileset>> TilesetLoader::finalize(Tileset::Decoded decoded, labrador::LoadContext& context) {
    auto texture = context.load<dalmatian::Texture>(decoded.texture);
    const int last = decoded.tiles.empty() ? -1 : decoded.tiles.rbegin()->first;
    auto tileset = std::make_unique<Tileset>(std::move(decoded), std::move(texture));
    if (const auto count = tileset->tileCount(); count && *count == 0) {
        return invalid("the image is smaller than one tile");
    } else if (count && last >= *count) {
        MUTT_LOG_WARN("dachshund", "{} describes tile {}, but its image has only {} tiles", context.path(), last, *count);
    }
    return tileset;
}

labrador::AssetMemory Tileset::memoryUse() const {
    std::size_t bytes = 0;
    for (const auto& [number, tile] : data_.tiles) {
        bytes += sizeof(Tile) + tile.polygon.capacity() * sizeof(Vec2);
        for (const auto& [name, value] : tile.properties) {
            bytes += sizeof(value) + name.size();
        }
    }
    return {.main = bytes};
}

}  // namespace mutt::dachshund
