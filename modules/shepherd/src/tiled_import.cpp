#include "mutt/shepherd/tiled_import.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string_view>
#include <utility>

#include "mutt/boxer/collider.h"
#include "mutt/collie/serialize.h"
#include "mutt/corgi/prefab_edit.h"
#include "mutt/corgi/scene.h"
#include "mutt/dachshund/tilemap.h"
#include "mutt/dalmatian/rendering_service.h"
#include "mutt/shepherd/asset_commands.h"

namespace mutt::shepherd {

// One file that an import makes.
struct TiledOutput {
    std::string path;
    std::string content;  // text, or the bytes of an image
    bool isImage = false;
    labrador::AssetEntry entry;  // as in its .meta file
};

namespace {

using collie::Array;
using collie::Object;
using collie::Value;
using dachshund::PlacedTile;
using dachshund::TileOrientation;
using newfoundland::joinPath;

constexpr std::string_view root = "res://";

Error invalid(std::string text) { return Error(ErrorCode::InvalidData, std::move(text)); }
Error unsupported(std::string text) { return Error(ErrorCode::Unsupported, std::move(text)); }

// --- Reading JSON ---

const Array& listIn(const Object& object, std::string_view key) {
    static const Array none;
    const Value* value = object.find(key);
    return value && value->asArray() ? *value->asArray() : none;
}
std::string textIn(const Object& object, std::string_view key) {
    const Value* value = object.find(key);
    return value && value->asString() ? *value->asString() : std::string();
}
double numberIn(const Object& object, std::string_view key, double otherwise = 0.0) {
    const Value* value = object.find(key);
    return value && value->isNumber() ? value->number() : otherwise;
}
bool flagIn(const Object& object, std::string_view key, bool otherwise = false) {
    const Value* value = object.find(key);
    return value && value->asBool() ? *value->asBool() : otherwise;
}
Result<int> wholeIn(const Object& object, std::string_view key, std::int64_t smallest, std::int64_t largest) {
    const Value* value = object.find(key);
    const std::int64_t* number = value ? value->asInt() : nullptr;
    if (!number || *number < smallest || *number > largest) {
        return invalid(std::format("\"{}\" must be a whole number from {} to {}", key, smallest, largest));
    }
    return static_cast<int>(*number);
}
// "type" is the name before and after Tiled 1.9.
std::string kindOf(const Object& object) {
    const std::string kind = textIn(object, "type");
    return kind.empty() ? textIn(object, "class") : kind;
}

// --- Paths and text ---

std::string folderOfFile(const std::string& path) { return path.substr(0, path.rfind('/')); }
std::string extensionOfFile(const std::string& path) { return labrador::extensionOf(path); }
std::string stemOf(const std::string& path) {
    const std::string name = path.substr(path.rfind('/') + 1);
    return name.substr(0, name.rfind('.'));
}
bool isAbsolute(std::string_view path) { return path.starts_with('/') || (path.size() > 1 && path[1] == ':'); }

std::vector<std::string> partsOf(std::string_view path) {
    std::vector<std::string> parts;
    while (!path.empty()) {
        const std::size_t end = std::min(path.find('/'), path.size());
        const std::string_view part = path.substr(0, end);
        if (part == ".." && !parts.empty() && parts.back() != "..") {
            parts.pop_back();
        } else if (!part.empty() && part != ".") {
            parts.emplace_back(part);
        }
        path.remove_prefix(std::min(end + 1, path.size()));
    }
    return parts;
}
std::string joined(std::span<const std::string> parts) {
    std::string path;
    for (const std::string& part : parts) {
        path += (path.empty() ? "" : "/") + part;
    }
    return path;
}
// The full path of a file that another one names.
std::string resolve(const std::string& folder, std::string path) {
    std::ranges::replace(path, '\\', '/');
    const std::string full = isAbsolute(path) ? path : joinPath(folder, path);
    return (full.starts_with('/') ? "/" : "") + joined(partsOf(full));
}
// The path as it is seen from the folder. A path on another disk stays complete.
std::string relativeTo(const std::string& folder, const std::string& path) {
    const std::vector<std::string> from = partsOf(folder);
    const std::vector<std::string> to = partsOf(path);
    std::size_t same = 0;
    while (same < from.size() && same < to.size() && from[same] == to[same]) {
        ++same;
    }
    if (same == 0) {
        return path;
    }
    std::vector<std::string> parts(from.size() - same, "..");
    parts.insert(parts.end(), to.begin() + static_cast<std::ptrdiff_t>(same), to.end());
    return joined(parts);
}

std::string fileNameFor(std::string name, const std::string& otherwise) {
    std::ranges::replace_if(name, [](char c) {
        return static_cast<unsigned char>(c) < 32 || std::string_view("/\\:*?\"<>|").find(c) != std::string_view::npos;
    }, '_');
    return checkFileName(name) ? name : otherwise;
}

// FNV-1a. Version control may change the ends of lines, which are left out.
std::uint64_t hashOf(std::string_view text) {
    std::uint64_t hash = 14695981039346656037ull;
    for (const char c : text) {
        if (c != '\r') {
            hash = (hash ^ static_cast<unsigned char>(c)) * 1099511628211ull;
        }
    }
    return hash == 0 ? 1 : hash;
}
// The same every time, so that changes to an instance of the prefab still find what they belong to.
std::string idFor(std::string_view what, std::int64_t number = 0, std::string_view part = {}) {
    return Id64{hashOf(std::format("{} {} {}", what, number, part))}.toString();
}

// --- Tiles ---

constexpr std::uint32_t mirroredFlag = 0x80000000u;
constexpr std::uint32_t upsideDownFlag = 0x40000000u;
constexpr std::uint32_t acrossFlag = 0x20000000u;
constexpr std::uint32_t numberMask = 0x0FFFFFFFu;

TileOrientation orientationOf(std::uint32_t tile) {
    // Tiled first swaps the sides at the diagonal from the top left, and then mirrors.
    TileOrientation orientation;
    if (tile & acrossFlag) {
        orientation = {true, 90};
    }
    if (tile & mirroredFlag) {
        orientation = orientation.mirroredX();
    }
    if (tile & upsideDownFlag) {
        orientation = orientation.mirroredY();
    }
    return orientation;
}

std::optional<std::string> decodeBase64(std::string_view text) {
    std::string bytes;
    std::uint32_t bits = 0;
    int count = 0;
    for (const char c : text) {
        if (c == '=' || c == '\n' || c == '\r' || c == ' ') {
            continue;
        }
        const std::size_t digit =
            std::string_view("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/").find(c);
        if (digit == std::string_view::npos) {
            return std::nullopt;
        }
        bits = bits << 6 | static_cast<std::uint32_t>(digit);
        count += 6;
        if (count >= 8) {
            count -= 8;
            bytes += static_cast<char>(bits >> count & 0xFF);
        }
    }
    return bytes;
}

// The tiles of a layer or of a part of it.
Result<std::vector<std::uint32_t>> readTiles(const Object& layer, const Object& owner, std::size_t expected) {
    const Value* data = owner.find("data");
    std::vector<std::uint32_t> tiles;
    if (!textIn(layer, "compression").empty()) {
        return unsupported("its tiles are compressed. In Tiled, set Tile Layer Format in the properties of the map to CSV "
                           "or to Base64 (uncompressed)");
    }
    if (data && data->asArray()) {
        for (const Value& item : *data->asArray()) {
            const std::int64_t* tile = item.asInt();
            if (!tile || *tile < 0 || *tile > 0xFFFFFFFFll) {
                return invalid("its data has something that is not a tile");
            }
            tiles.push_back(static_cast<std::uint32_t>(*tile));
        }
    } else if (data && data->asString()) {
        const auto bytes = decodeBase64(*data->asString());
        if (!bytes) {
            return invalid("its data is not Base64");
        }
        for (std::size_t i = 0; i + 4 <= bytes->size(); i += 4) {
            std::uint32_t tile = 0;
            for (std::size_t byte = 0; byte < 4; ++byte) {
                tile |= static_cast<std::uint32_t>(static_cast<unsigned char>((*bytes)[i + byte])) << (8 * byte);
            }
            tiles.push_back(tile);
        }
    }
    if (tiles.size() != expected) {
        return invalid(std::format("it has {} tiles instead of {}", tiles.size(), expected));
    }
    return tiles;
}

int floorDivide(int value, int divisor) { return (value >= 0 ? value : value - divisor + 1) / divisor; }

struct SourceTileset {
    std::string name;
    std::string origin;     // of its asset
    std::string directory;  // that its paths start from
    Object data;
    int first = 0;
    dalmatian::PixelSize tile{};
    int margin = 0;
    int spacing = 0;
    int columns = 0;
    int count = 0;
    std::string alignment;
    std::string texture;  // the path in the project
    Value textureReference{};
    Value reference{};
    std::map<int, const Object*> tiles{};
};

// What applies to everything in a group.
struct Surroundings {
    std::string parent;
    bool visible = true;
    float opacity = 1.0f;
};

// A property of an object in the map.
struct GivenProperty {
    std::string name;
    std::string type;
    Value value;
};

// The properties of a script, for objects that become instances.
struct PrefabScripts {
    struct Script {
        std::string component;
        const collie::TypeInfo* properties = nullptr;
    };
    std::unique_ptr<corgi::World> world;
    std::vector<Script> scripts;
    Value reference;
};

class Importer {
public:
    Importer(const Document& document, const std::string& mapFile, const std::string& prefab)
        : document_(document), files_(document.engine().assets().files()), project_(document.engine().project().folder),
          mapFile_(resolve("", mapFile)), folder_(folderOf(prefab)), prefab_(prefab),
          unit_(document.world().service<dalmatian::RenderingService>()->pixelsPerUnit()) {}

    Result<TiledPlan> plan() {
        MUTT_TRY(checkFileName(nameOf(prefab_)));
        MUTT_TRY_ASSIGN(const Object map, readFile(mapFile_, "map"));
        MUTT_TRY(readMap(map));
        TiledPlan result{.prefab = prefab_, .changed = {}, .warning = {}, .outputs = {}};
        if (!leftOut_.empty()) {
            std::string list;
            for (const std::string& item : leftOut_) {
                list += (list.empty() ? "" : ", ") + item;
            }
            result.warning = "The engine has no use for these, so they were left out: " + list + ".";
        }
        for (const TiledOutput& output : outputs_) {
            if (!isOurs(output)) {
                result.changed.push_back(output.path);
            }
        }
        result.outputs = std::make_shared<const std::vector<TiledOutput>>(std::move(outputs_));
        return result;
    }

private:
    // --- Files ---

    Result<Object> readFile(const std::string& path, std::string_view type) {
        const std::string extension = extensionOfFile(path);
        if (extension == ".tmx" || extension == ".tsx") {
            return unsupported(std::format("{} is in Tiled's XML format. Open it in Tiled, and choose File > Export As with "
                                           "the type \"JSON {} files\"",
                                           path, type));
        }
        MUTT_TRY_ASSIGN(const std::string text, files_.readText(path));
        auto parsed = collie::parse(text);
        if (!parsed) {
            return std::move(parsed).error().withContext(path);
        }
        Object* object = parsed->asObject();
        if (!object || textIn(*object, "type") != type) {
            return invalid(std::format("{} is not a {} of Tiled", path, type));
        }
        return std::move(*object);
    }
    std::string fullPath(const std::string& path) const { return joinPath(project_, path.substr(root.size())); }
    // The path in the project. Empty for a file somewhere else.
    std::string inProject(const std::string& full) const {
        const std::string relative = relativeTo(resolve("", project_), full);
        return relative.starts_with("..") || isAbsolute(relative) ? std::string() : std::string(root) + relative;
    }
    const labrador::AssetEntry* entryOf(const std::string& path) const {
        return document_.engine().assets().index().find(path);
    }
    static Value referenceTo(const labrador::AssetEntry& entry) {
        Object reference;
        reference.set("$asset", entry.id.toString());
        reference.set("path", entry.path);
        return reference;
    }

    // Decides where an asset goes: where an earlier import has put it, or into the folder.
    labrador::AssetEntry place(const std::string& importer, const std::string& origin, const std::string& name,
                               const std::string& extension) const {
        const auto isTaken = [&](const std::string& path) {
            return std::ranges::find(outputs_, path, &TiledOutput::path) != outputs_.end();
        };
        const labrador::AssetEntry* known = nullptr;
        for (const auto& [path, entry] : document_.engine().assets().index().entries()) {
            if (entry.importer == importer && entry.origin.file == origin && !isTaken(path) &&
                (!known || folderOf(path) == folder_)) {
                known = &entry;
            }
        }
        if (known) {
            return *known;
        }
        std::string path = pathIn(folder_, name + extension);
        for (int number = 2; isTaken(path); ++number) {
            path = pathIn(folder_, std::format("{} {}{}", name, number, extension));
        }
        const labrador::AssetEntry* there = entryOf(path);
        return {.id = there ? there->id : Id128::random(), .path = path, .importer = importer,
                .settings = there ? there->settings : Object()};
    }
    void add(labrador::AssetEntry entry, const std::string& origin, std::string content, bool isImage = false) {
        entry.origin = {origin, Id64{hashOf(content)}.toString()};
        outputs_.push_back({entry.path, std::move(content), isImage, entry});
    }
    // Whether the file can be replaced without a question.
    bool isOurs(const TiledOutput& output) const {
        const auto bytes = files_.isFile(fullPath(output.path)) ? contentOf(fullPath(output.path)) : std::nullopt;
        if (!bytes || hashOf(*bytes) == hashOf(output.content)) {
            return true;
        }
        const labrador::AssetEntry* entry = entryOf(output.path);
        return entry && entry->origin.file == output.entry.origin.file &&
               entry->origin.hash == Id64{hashOf(*bytes)}.toString();
    }
    std::optional<std::string> contentOf(const std::string& full) const {
        const auto bytes = files_.read(full);
        return bytes ? std::optional(std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size()))
                     : std::nullopt;
    }

    // --- The map ---

    Result<void> readMap(const Object& map) {
        if (const std::string kind = textIn(map, "orientation"); kind != "orthogonal") {
            return unsupported(std::format("the map is {}. Only orthogonal maps can be imported", kind));
        }
        MUTT_TRY_ASSIGN(tile_.width, wholeIn(map, "tilewidth", 1, 16384));
        MUTT_TRY_ASSIGN(tile_.height, wholeIn(map, "tileheight", 1, 16384));
        infinite_ = flagIn(map, "infinite");
        if (!infinite_) {
            MUTT_TRY_ASSIGN(width_, wholeIn(map, "width", 1, 100000));
            MUTT_TRY_ASSIGN(height_, wholeIn(map, "height", 1, 100000));
        }
        const std::string origin = relativeTo(resolve("", project_), mapFile_);
        const std::string name = fileNameFor(stemOf(mapFile_), "map");
        labrador::AssetEntry combined = place("tileset", origin, name, ".tileset");
        const auto& reserved = combined.path;
        MUTT_TRY(readTilesets(map, origin, reserved));

        // Layers use tiles by their number in the whole map, so all tilesets of this size are there, used or not.
        std::vector<SourceTileset*> usable;
        for (SourceTileset& tileset : tilesets_) {
            if (tileset.tile == tile_) {
                usable.push_back(&tileset);
            }
        }
        if (usable.size() == 1) {
            tilesetReference_ = usable.front()->reference;
            firstNumber_ = usable.front()->first;
        } else if (!usable.empty()) {
            Array parts;
            for (const SourceTileset* tileset : usable) {
                Object part;
                part.set("first", tileset->first - 1);
                part.set("tileset", tileset->reference);
                parts.emplace_back(std::move(part));
            }
            Object file = collie::makeFile("mutt.tileset", 2);
            file.set("tilesets", std::move(parts));
            MUTT_TRY_ASSIGN(std::string text, collie::write(std::move(file)));
            tilesetReference_ = referenceTo(combined);
            add(std::move(combined), origin, std::move(text));
        }

        Object top;
        top.set("id", idFor("map"));
        top.set("name", stemOf(prefab_.substr(root.size())));
        Array components;
        MUTT_TRY(addValues(components, idFor("map", 0, "values"), map, {}));
        top.set("components", std::move(components));
        objects_.emplace_back(std::move(top));
        // Objects can refer to others that come later.
        MUTT_TRY(findObjects(map));
        MUTT_TRY(readLayers(map, {.parent = idFor("map")}));

        Object file = collie::makeFile("mutt.prefab", corgi::sceneVersion);
        file.set("objects", std::move(objects_));
        MUTT_TRY_ASSIGN(std::string text, collie::write(std::move(file)));
        const labrador::AssetEntry* there = entryOf(prefab_);
        add({.id = there ? there->id : Id128::random(), .path = prefab_, .importer = "prefab",
             .settings = there ? there->settings : Object()},
            origin, std::move(text));
        return {};
    }

    // --- Tilesets ---

    Result<void> readTilesets(const Object& map, const std::string& mapOrigin, const std::string& reserved) {
        tilesets_.reserve(listIn(map, "tilesets").size());  // because tiles are pointers into them
        std::set<std::string> names;
        for (const Value& item : listIn(map, "tilesets")) {
            const Object* entry = item.asObject();
            if (!entry) {
                return invalid("a tileset in the map is not an object");
            }
            SourceTileset& tileset = tilesets_.emplace_back();
            MUTT_TRY_ASSIGN(tileset.first, wholeIn(*entry, "firstgid", 1, dachshund::Tileset::mostTiles));
            if (const std::string source = textIn(*entry, "source"); !source.empty()) {
                const std::string file = resolve(folderOfFile(mapFile_), source);
                MUTT_TRY_ASSIGN(tileset.data, readFile(file, "tileset"));
                tileset.directory = folderOfFile(file);
                tileset.origin = relativeTo(resolve("", project_), file);
                tileset.name = stemOf(file);
            } else {
                tileset.data = *entry;
                tileset.directory = folderOfFile(mapFile_);
                tileset.name = textIn(tileset.data, "name");
                tileset.origin = mapOrigin + "#" + tileset.name;
                if (!names.insert(tileset.name).second) {
                    return invalid(std::format("the map has two tilesets called \"{}\"", tileset.name));
                }
            }
            if (auto result = readTileset(tileset, reserved); !result) {
                return std::move(result).error().withContext(std::format("tileset \"{}\"", tileset.name));
            }
        }
        std::ranges::sort(tilesets_, {}, &SourceTileset::first);
        return {};
    }

    Result<void> readTileset(SourceTileset& tileset, const std::string& reserved) {
        const Object& data = tileset.data;
        const std::string image = textIn(data, "image");
        if (image.empty()) {
            return unsupported("it is made of separate images. Only tilesets with one image can be imported");
        }
        MUTT_TRY_ASSIGN(tileset.tile.width, wholeIn(data, "tilewidth", 1, 16384));
        MUTT_TRY_ASSIGN(tileset.tile.height, wholeIn(data, "tileheight", 1, 16384));
        MUTT_TRY_ASSIGN(tileset.columns, wholeIn(data, "columns", 1, 16384));
        MUTT_TRY_ASSIGN(tileset.count, wholeIn(data, "tilecount", 1, dachshund::Tileset::mostTiles - tileset.first));
        tileset.margin = static_cast<int>(numberIn(data, "margin"));
        tileset.spacing = static_cast<int>(numberIn(data, "spacing"));
        tileset.alignment = textIn(data, "objectalignment");
        // The engine wants the margin on all sides, and Tiled only at the left and at the top.
        const int width = static_cast<int>(numberIn(data, "imagewidth"));
        if ((width - 2 * tileset.margin + tileset.spacing) / (tileset.tile.width + tileset.spacing) != tileset.columns) {
            return unsupported(std::format("its image is too narrow for {} columns with a margin of {} pixels on both sides",
                                           tileset.columns, tileset.margin));
        }
        if (const Value* offset = data.find("tileoffset"); offset && offset->asObject() &&
            (numberIn(*offset->asObject(), "x") != 0.0 || numberIn(*offset->asObject(), "y") != 0.0)) {
            leftOut_.insert("drawing offsets of tilesets");
        }
        if (!textIn(data, "transparentcolor").empty()) {
            leftOut_.insert("transparent colours of tilesets");
        }
        MUTT_TRY(readImage(tileset, resolve(tileset.directory, image)));

        Object tiles;
        std::map<int, Value> sorted;
        for (const Value& item : listIn(data, "tiles")) {
            const Object* tile = item.asObject();
            if (!tile) {
                return invalid("a tile is not an object");
            }
            MUTT_TRY_ASSIGN(const int number, wholeIn(*tile, "id", 0, dachshund::Tileset::mostTiles));
            tileset.tiles[number] = tile;
            auto described = describeTile(tileset, *tile);
            if (!described) {
                return std::move(described).error().withContext(std::format("tile {}", number));
            }
            if (!described->empty()) {
                sorted.emplace(number, std::move(described).value());
            }
        }
        for (auto& [number, tile] : sorted) {
            tiles.set(std::to_string(number), std::move(tile));
        }
        Object file = collie::makeFile("mutt.tileset", 1);
        file.set("texture", tileset.textureReference);
        file.set("tileSize", Array{tileset.tile.width, tileset.tile.height});
        if (tileset.margin != 0) {
            file.set("margin", tileset.margin);
        }
        if (tileset.spacing != 0) {
            file.set("spacing", tileset.spacing);
        }
        file.set("tiles", std::move(tiles));
        MUTT_TRY_ASSIGN(std::string text, collie::write(std::move(file)));
        std::string name = fileNameFor(tileset.name, "tiles");
        if (pathIn(folder_, name + ".tileset") == reserved) {
            name += " tiles";  // the name belongs to the combined one
        }
        labrador::AssetEntry entry = place("tileset", tileset.origin, name, ".tileset");
        tileset.reference = referenceTo(entry);
        if (std::ranges::find(outputs_, entry.path, &TiledOutput::path) == outputs_.end()) {
            add(std::move(entry), tileset.origin, std::move(text));
        }
        return {};
    }

    Result<void> readImage(SourceTileset& tileset, const std::string& file) {
        if (const std::string path = inProject(file); !path.empty()) {
            const labrador::AssetEntry* entry = entryOf(path);
            if (!entry || entry->importer != "texture") {
                return Error(ErrorCode::NotFound, std::format("there is no image {} that the engine can use", path));
            }
            tileset.texture = path;
            tileset.textureReference = referenceTo(*entry);
            return {};
        }
        if (document_.engine().assets().canLoad(file) && extensionOfFile(file) == ".png") {
            auto bytes = contentOf(file);
            if (!bytes) {
                return Error(ErrorCode::NotFound, "there is no image " + file);
            }
            const std::string origin = relativeTo(resolve("", project_), file);
            const auto same = std::ranges::find_if(outputs_, [&](const TiledOutput& output) {
                return output.isImage && output.entry.origin.file == origin;
            });
            labrador::AssetEntry entry =
                same != outputs_.end() ? same->entry
                                       : place("texture", origin, fileNameFor(stemOf(file), "tiles"), ".png");
            tileset.texture = entry.path;
            tileset.textureReference = referenceTo(entry);
            if (same == outputs_.end()) {
                add(std::move(entry), origin, std::move(*bytes), true);
            }
            return {};
        }
        return unsupported(std::format("its image {} is not a PNG", file));
    }

    Result<Object> describeTile(const SourceTileset& tileset, const Object& tile) {
        Object result;
        if (tile.contains("animation")) {
            leftOut_.insert("animated tiles");
        }
        bool solid = false;
        Object values;
        if (const std::string kind = kindOf(tile); !kind.empty()) {
            values.set("kind", kind);
        }
        for (const GivenProperty& property : propertiesOf(tile, tileset.directory)) {
            if (property.name == "solid" && property.type == "bool") {
                solid = *property.value.asBool();
            } else if (property.type == "object") {
                leftOut_.insert(std::format("the property \"{}\" of a tile, which refers to an object", property.name));
            } else {
                values.set(property.name, property.value);
            }
        }
        const Value* group = tile.find("objectgroup");
        std::vector<const Object*> shapes;
        if (group && group->asObject()) {
            for (const Value& item : listIn(*group->asObject(), "objects")) {
                if (item.asObject()) {
                    shapes.push_back(item.asObject());
                }
            }
        }
        if (shapes.size() > 1) {
            leftOut_.insert("the second and further collision shapes of a tile");
        }
        if (!shapes.empty()) {
            MUTT_TRY_ASSIGN(Value shape, shapeOf(tileset.tile, *shapes.front()));
            result.set("collision", std::move(shape));
        } else if (solid) {
            result.set("collision", "full");
        }
        if (!values.empty()) {
            result.set("properties", std::move(values));
        }
        return result;
    }

    static Result<Value> shapeOf(dalmatian::PixelSize tile, const Object& shape) {
        if (flagIn(shape, "ellipse") || flagIn(shape, "capsule") || flagIn(shape, "point") || shape.contains("polyline")) {
            return unsupported("its collision shape is not a rectangle or a polygon");
        }
        std::vector<Vec2> corners;
        if (shape.contains("polygon")) {
            corners = pointsOf(shape, "polygon");
        } else {
            const auto width = static_cast<float>(numberIn(shape, "width"));
            const auto height = static_cast<float>(numberIn(shape, "height"));
            corners = {{0, 0}, {width, 0}, {width, height}, {0, height}};
        }
        const auto size = Vec2{static_cast<float>(tile.width), static_cast<float>(tile.height)};
        const double angle = numberIn(shape, "rotation") * 3.14159265358979323846 / 180.0;
        const Vec2 position{static_cast<float>(numberIn(shape, "x")), static_cast<float>(numberIn(shape, "y"))};
        std::vector<Vec2> points;
        for (const Vec2 corner : corners) {
            const auto x = static_cast<float>(corner.x * std::cos(angle) - corner.y * std::sin(angle));
            const auto y = static_cast<float>(corner.x * std::sin(angle) + corner.y * std::cos(angle));
            Vec2 point{position.x + x, size.y - (position.y + y)};
            // Someone who draws by hand often ends a bit outside.
            constexpr float tolerance = 0.5f;
            if (point.x < -tolerance || point.y < -tolerance || point.x > size.x + tolerance ||
                point.y > size.y + tolerance) {
                return unsupported("its collision shape is larger than the tile");
            }
            point = {std::clamp(point.x, 0.0f, size.x), std::clamp(point.y, 0.0f, size.y)};
            points.push_back(point);
        }
        const auto isCorner = [&](Vec2 point) {
            return (point.x == 0.0f || point.x == size.x) && (point.y == 0.0f || point.y == size.y);
        };
        if (!shape.contains("polygon") && std::ranges::all_of(points, isCorner) && points[0] != points[2] &&
            points[0] != points[1] && points[1] != points[2]) {
            return Value("full");
        }
        if (!boxer::isConvex(points)) {
            return unsupported("its collision shape must have 3 to 8 points and be convex");
        }
        Array list;
        for (const Vec2 point : points) {
            list.emplace_back(Array{point.x, point.y});
        }
        return Value(std::move(list));
    }

    // --- Properties ---

    // Those that have a value the engine can use. A file is seen from the folder, and becomes a path in the project.
    std::vector<GivenProperty> propertiesOf(const Object& owner, const std::string& folder) {
        std::vector<GivenProperty> result;
        for (const Value& item : listIn(owner, "properties")) {
            const Object* property = item.asObject();
            const Value* value = property ? property->find("value") : nullptr;
            if (!value) {
                continue;
            }
            GivenProperty given{textIn(*property, "name"), textIn(*property, "type"), *value};
            given.type = given.type.empty() ? "string" : given.type;
            const bool isText = value->asString() != nullptr;
            if (given.type == "file" && isText && !value->asString()->empty()) {
                const std::string path = value->asString()->starts_with(root)
                                             ? *value->asString()
                                             : inProject(resolve(folder, *value->asString()));
                if (path.empty()) {
                    leftOut_.insert(std::format("the property \"{}\", which names a file outside of the project",
                                                given.name));
                    continue;
                }
                given.value = path;
            } else if (given.type == "color" && isText) {
                const auto color = colorOf(*value->asString());
                if (!color) {
                    continue;  // none was chosen
                }
                given.value = *color;
            } else if (!((given.type == "string" || given.type == "file") && isText) &&
                       !((given.type == "int" || given.type == "float") && value->isNumber()) &&
                       !(given.type == "bool" && value->asBool()) && !(given.type == "object" && value->asInt())) {
                leftOut_.insert(std::format("the property \"{}\", which is a {}", given.name, given.type));
                continue;
            }
            result.push_back(std::move(given));
        }
        return result;
    }
    // Tiled puts the opacity first.
    static std::optional<std::string> colorOf(const std::string& text) {
        const std::string ordered = text.size() == 9 ? "#" + text.substr(3) + text.substr(1, 2) : text;
        const auto color = Color::parse(ordered);
        return color ? std::optional(color->toString()) : std::nullopt;
    }
    std::optional<Value> objectReference(const Value& id) const {
        const auto known = objectIds_.find(*id.asInt());
        if (known == objectIds_.end()) {
            return std::nullopt;
        }
        Object reference;
        reference.set("$object", known->second);
        return reference;
    }

    Value valuesOf(const std::vector<GivenProperty>& properties) {
        Array list;
        for (const GivenProperty& property : properties) {
            Object item;
            item.set("name", property.name);
            if (property.type == "object") {
                if (auto reference = objectReference(property.value)) {
                    item.set("object", std::move(*reference));
                }
            } else {
                item.set(property.type == "bool"                                ? "flag"
                         : property.type == "color"                             ? "color"
                         : property.type == "int" || property.type == "float" ? "number"
                                                                                : "text",
                         property.value);
            }
            list.emplace_back(std::move(item));
        }
        return list;
    }
    // A MapObject for something that is not an object in Tiled, if it has anything to say.
    Result<void> addValues(Array& components, const std::string& id, const Object& owner,
                           std::initializer_list<std::string_view> used) {
        std::vector<GivenProperty> properties = propertiesOf(owner, folderOfFile(mapFile_));
        std::erase_if(properties, [&](const GivenProperty& property) {
            return std::ranges::find(used, property.name) != used.end();
        });
        // For the map and its layers, "type" says what they are for Tiled.
        const std::string kind = textIn(owner, "class");
        if (properties.empty() && kind.empty()) {
            return {};
        }
        Object values;
        if (!kind.empty()) {
            values.set("kind", kind);
        }
        if (!properties.empty()) {
            values.set("properties", valuesOf(properties));
        }
        components.emplace_back(component(id, "MapObject", std::move(values)));
        return {};
    }
    static Object component(const std::string& id, const char* type, Object properties, bool enabled = true) {
        Object result;
        result.set("id", id);
        result.set("type", type);
        if (!enabled) {
            result.set("enabled", false);
        }
        result.set("properties", std::move(properties));
        return result;
    }

    // --- Layers ---

    Result<void> findObjects(const Object& owner) {
        for (const Value& item : listIn(owner, "layers")) {
            if (!item.asObject()) {
                return invalid("a layer is not an object");
            }
            for (const Value& object : listIn(*item.asObject(), "objects")) {
                if (!object.asObject()) {
                    return invalid("an object of the map is not an object");
                }
                if (object.asObject()->contains("text")) {
                    continue;
                }
                MUTT_TRY_ASSIGN(const int id, wholeIn(*object.asObject(), "id", 1, 0x7FFFFFFF));
                objectIds_[id] = idFor("object", id);
            }
            MUTT_TRY(findObjects(*item.asObject()));
        }
        return {};
    }

    Result<void> readLayers(const Object& owner, const Surroundings& around) {
        for (const Value& item : listIn(owner, "layers")) {
            const Object& layer = *item.asObject();
            if (auto result = readLayer(layer, around); !result) {
                return std::move(result).error().withContext(std::format("layer \"{}\"", textIn(layer, "name")));
            }
        }
        return {};
    }

    Result<void> readLayer(const Object& layer, const Surroundings& around) {
        const std::string type = textIn(layer, "type");
        if (type == "imagelayer") {
            leftOut_.insert("image layers");
            return {};
        }
        if (type != "tilelayer" && type != "objectgroup" && type != "group") {
            return unsupported(std::format("its type \"{}\" is unknown", type));
        }
        if (numberIn(layer, "parallaxx", 1.0) != 1.0 || numberIn(layer, "parallaxy", 1.0) != 1.0) {
            leftOut_.insert("parallax");
        }
        if (!textIn(layer, "tintcolor").empty()) {
            leftOut_.insert("tint colours of layers");
        }
        if (const std::string mode = textIn(layer, "mode"); !mode.empty() && mode != "normal") {
            leftOut_.insert("blend modes of layers");
        }
        MUTT_TRY_ASSIGN(const int number, wholeIn(layer, "id", 1, 0x7FFFFFFF));
        const Surroundings inside{idFor("layer", number), around.visible && flagIn(layer, "visible", true),
                                  around.opacity * static_cast<float>(numberIn(layer, "opacity", 1.0))};
        Object object;
        object.set("id", inside.parent);
        object.set("name", textIn(layer, "name").empty() ? "Layer" : textIn(layer, "name"));
        object.set("parent", around.parent);
        const Vec2 offset{static_cast<float>(numberIn(layer, "offsetx")) / unit_,
                          0.0f - static_cast<float>(numberIn(layer, "offsety")) / unit_};
        if (offset != Vec2{}) {
            Object transform;
            transform.set("position", Array{offset.x, offset.y});
            object.set("transform", std::move(transform));
        }
        Array components;
        if (type == "tilelayer") {
            MUTT_TRY_ASSIGN(Object tilemap, tilemapOf(layer, inside));
            components.emplace_back(component(idFor("layer", number, "tilemap"), "Tilemap", std::move(tilemap)));
        }
        MUTT_TRY(addValues(components, idFor("layer", number, "values"), layer, {"solid"}));
        object.set("components", std::move(components));
        objects_.emplace_back(std::move(object));
        if (type == "objectgroup") {
            MUTT_TRY(readObjects(layer, inside));
            ++order_;
        }
        return readLayers(layer, inside);
    }

    Result<Object> tilemapOf(const Object& layer, const Surroundings& around) {
        std::map<std::pair<int, int>, std::vector<PlacedTile>> chunks;
        const auto put = [&](const Object& data, int left, int top, int width, int height) -> Result<void> {
            MUTT_TRY_ASSIGN(const auto tiles,
                            readTiles(layer, data, static_cast<std::size_t>(width) * static_cast<std::size_t>(height)));
            for (std::size_t i = 0; i < tiles.size(); ++i) {
                if ((tiles[i] & numberMask) == 0) {
                    continue;
                }
                const int x = left + static_cast<int>(i % static_cast<std::size_t>(width));
                const int fromTop = top + static_cast<int>(i / static_cast<std::size_t>(width));
                const int y = height_ - 1 - fromTop;
                auto placed = tileFor(tiles[i]);
                if (!placed) {
                    return std::move(placed).error().withContext(std::format("the tile at {}, {}", x, fromTop));
                }
                constexpr int side = dachshund::Tilemap::chunkSize;
                const int column = floorDivide(x, side);
                const int row = floorDivide(y, side);
                std::vector<PlacedTile>& chunk = chunks[{column, row}];
                chunk.resize(static_cast<std::size_t>(side) * side);
                chunk[static_cast<std::size_t>((y - row * side) * side + x - column * side)] = *placed;
            }
            return {};
        };
        if (infinite_) {
            for (const Value& item : listIn(layer, "chunks")) {
                const Object* chunk = item.asObject();
                if (!chunk) {
                    return invalid("a part of its tiles is not an object");
                }
                constexpr int farthest = 1'000'000'000;
                MUTT_TRY_ASSIGN(const int x, wholeIn(*chunk, "x", -farthest, farthest));
                MUTT_TRY_ASSIGN(const int y, wholeIn(*chunk, "y", -farthest, farthest));
                MUTT_TRY_ASSIGN(const int width, wholeIn(*chunk, "width", 1, 100000));
                MUTT_TRY_ASSIGN(const int height, wholeIn(*chunk, "height", 1, 100000));
                MUTT_TRY(put(*chunk, x, y, width, height));
            }
        } else {
            MUTT_TRY(put(layer, 0, 0, width_, height_));
        }

        Object properties;
        if (!tilesetReference_.isNull()) {
            properties.set("tileset", tilesetReference_);
        }
        if (order_ != 0) {
            properties.set("order", order_);
        }
        ++order_;
        if (const float opacity = around.visible ? around.opacity : 0.0f; opacity != 1.0f) {
            properties.set("opacity", opacity);
        }
        for (const GivenProperty& property : propertiesOf(layer, folderOfFile(mapFile_))) {
            if (property.name == "solid" && property.type == "bool" && *property.value.asBool()) {
                properties.set("solid", true);
            }
        }
        if (!chunks.empty()) {
            Object cells;
            for (const auto& [position, tiles] : chunks) {
                cells.set(std::format("{},{}", position.first, position.second), dachshund::writeTiles(tiles));
            }
            properties.set("cells", std::move(cells));
        }
        return properties;
    }

    const SourceTileset* tilesetOf(std::uint32_t tile) const {
        const int number = static_cast<int>(tile & numberMask);
        const auto next = std::ranges::upper_bound(tilesets_, number, {}, &SourceTileset::first);
        if (next == tilesets_.begin() || number - std::prev(next)->first >= std::prev(next)->count) {
            return nullptr;
        }
        return &*std::prev(next);
    }
    Result<PlacedTile> tileFor(std::uint32_t tile) const {
        const SourceTileset* tileset = tilesetOf(tile);
        if (!tileset) {
            return invalid(std::format("no tileset has the tile {}", tile & numberMask));
        }
        if (tileset->tile != tile_) {
            return unsupported(std::format("the tiles of \"{}\" have {} by {} pixels, and those of the map {} by {}. In "
                                           "layers of tiles, both must be the same",
                                           tileset->name, tileset->tile.width, tileset->tile.height, tile_.width,
                                           tile_.height));
        }
        if ((tile & acrossFlag) && tile_.width != tile_.height) {
            return unsupported("only square tiles can be turned");
        }
        return PlacedTile(static_cast<int>(tile & numberMask) - firstNumber_, orientationOf(tile));
    }

    // --- Objects ---

    // From pixels of the map to the space of a layer.
    Vec2 pointAt(double x, double y) const {
        return {static_cast<float>(x) / unit_, static_cast<float>(height_ * tile_.height - y) / unit_};
    }
    static std::vector<Vec2> pointsOf(const Object& object, std::string_view key) {
        std::vector<Vec2> points;
        for (const Value& item : listIn(object, key)) {
            if (const Object* point = item.asObject()) {
                points.push_back({static_cast<float>(numberIn(*point, "x")), static_cast<float>(numberIn(*point, "y"))});
            }
        }
        return points;
    }

    Result<void> readObjects(const Object& layer, const Surroundings& around) {
        std::vector<const Object*> objects;
        for (const Value& item : listIn(layer, "objects")) {
            objects.push_back(item.asObject());
        }
        // The one that is created last is on top.
        if (textIn(layer, "draworder") != "index") {
            std::ranges::stable_sort(objects, {}, [](const Object* object) { return numberIn(*object, "y"); });
        }
        for (const Object* object : objects) {
            if (object->contains("text")) {
                leftOut_.insert("text objects");
                continue;
            }
            if (auto result = readObject(*object, around); !result) {
                return std::move(result).error().withContext(
                    std::format("object {} \"{}\"", static_cast<int>(numberIn(*object, "id")), textIn(*object, "name")));
            }
        }
        return {};
    }

    Result<void> readObject(const Object& source, const Surroundings& around) {
        if (source.contains("template")) {
            return unsupported("it is made from a template. In Tiled, choose Edit > Preferences > Export Options > Detach "
                               "templates, and export the map");
        }
        MUTT_TRY_ASSIGN(const int id, wholeIn(source, "id", 1, 0x7FFFFFFF));
        const auto tile = static_cast<std::uint32_t>(static_cast<std::int64_t>(numberIn(source, "gid")));
        const SourceTileset* tileset = tile != 0 ? tilesetOf(tile) : nullptr;
        if (tile != 0 && !tileset) {
            return invalid(std::format("no tileset has the tile {}", tile & numberMask));
        }
        std::string kind = kindOf(source);
        std::vector<GivenProperty> properties = propertiesOf(source, folderOfFile(mapFile_));
        const int number = tileset ? static_cast<int>(tile & numberMask) - tileset->first : 0;
        // An object that shows a tile has what the tile has, unless it says something else.
        if (tileset && tileset->tiles.contains(number)) {
            const Object& shown = *tileset->tiles.at(number);
            kind = kind.empty() ? kindOf(shown) : kind;
            for (GivenProperty& property : propertiesOf(shown, tileset->directory)) {
                if (std::ranges::find(properties, property.name, &GivenProperty::name) == properties.end()) {
                    properties.push_back(std::move(property));
                }
            }
        }

        // The middle of the area, which turns around a corner or another point.
        const double width = numberIn(source, "width");
        const double height = numberIn(source, "height");
        const auto [alongX, alongY] = tileset ? anchorOf(tileset->alignment) : std::pair(0.0, 0.0);
        const double angle = numberIn(source, "rotation") * 3.14159265358979323846 / 180.0;
        const double toX = (0.5 - alongX) * width;
        const double toY = (0.5 - alongY) * height;
        const Vec2 position = pointAt(numberIn(source, "x") + toX * std::cos(angle) - toY * std::sin(angle),
                                      numberIn(source, "y") + toX * std::sin(angle) + toY * std::cos(angle));

        Object object;
        object.set("id", idFor("object", id));
        const std::string name = textIn(source, "name");
        object.set("name", !name.empty() ? name : !kind.empty() ? kind : "Object");
        object.set("parent", around.parent);
        Object transform;
        transform.set("position", Array{position.x, position.y});
        if (const double turned = std::remainder(-numberIn(source, "rotation"), 360.0); turned != 0.0) {
            transform.set("rotation", static_cast<float>(turned));
        }

        const auto prefab = std::ranges::find(properties, "prefab", &GivenProperty::name);
        if (prefab != properties.end() && prefab->value.asString() && !prefab->value.asString()->empty()) {
            const std::string path = *prefab->value.asString();
            properties.erase(prefab);
            object.set("transform", std::move(transform));
            MUTT_TRY_ASSIGN(Object instance, instanceOf(path, properties));
            object.set("prefab", std::move(instance));
            objects_.emplace_back(std::move(object));
            return {};
        }

        Vec2 size{static_cast<float>(width) / unit_, static_cast<float>(height) / unit_};
        Array components;
        if (tileset) {
            const Vec2 natural{static_cast<float>(tileset->tile.width) / unit_,
                               static_cast<float>(tileset->tile.height) / unit_};
            if (size != natural && size.x > 0.0f && size.y > 0.0f) {
                transform.set("scale", Array{size.x / natural.x, size.y / natural.y});
            }
            size = natural;
            components.emplace_back(spriteOf(id, *tileset, number, tile, source, around));
        }
        object.set("transform", std::move(transform));
        Object values;
        if (!kind.empty()) {
            values.set("kind", kind);
        }
        if (size != Vec2{}) {
            values.set("size", Array{size.x, size.y});
        }
        const bool isPolygon = source.contains("polygon");
        if (isPolygon || source.contains("polyline")) {
            Array points;
            for (const Vec2 point : pointsOf(source, isPolygon ? "polygon" : "polyline")) {
                points.emplace_back(Array{point.x / unit_, 0.0f - point.y / unit_});
            }
            values.set("points", std::move(points));
        }
        if (isPolygon) {
            values.set("closed", true);
        }
        if (!properties.empty()) {
            values.set("properties", valuesOf(properties));
        }
        components.emplace_back(component(idFor("object", id, "values"), "MapObject", std::move(values)));
        object.set("components", std::move(components));
        objects_.emplace_back(std::move(object));
        return {};
    }

    // Which point of a tile is at the position of its object, as parts of its size from the top left.
    static std::pair<double, double> anchorOf(const std::string& alignment) {
        const bool isKnown = !alignment.empty() && alignment != "unspecified";
        const auto has = [&](std::string_view side) { return alignment.find(side) != std::string::npos; };
        if (!isKnown) {
            return {0.0, 1.0};
        }
        return {has("left") ? 0.0 : has("right") ? 1.0 : 0.5, has("top") ? 0.0 : has("bottom") ? 1.0 : 0.5};
    }

    Object spriteOf(int id, const SourceTileset& tileset, int number, std::uint32_t tile, const Object& source,
                    const Surroundings& around) const {
        Object sprite;
        sprite.set("sprite", tileset.textureReference);
        sprite.set("region", Array{tileset.margin + number % tileset.columns * (tileset.tile.width + tileset.spacing),
                                   tileset.margin + number / tileset.columns * (tileset.tile.height + tileset.spacing),
                                   tileset.tile.width, tileset.tile.height});
        const float opacity = around.opacity * static_cast<float>(numberIn(source, "opacity", 1.0));
        if (opacity != 1.0f) {
            sprite.set("tint", Color{1, 1, 1, opacity}.toString());
        }
        if (tile & mirroredFlag) {
            sprite.set("flipX", true);
        }
        if (tile & upsideDownFlag) {
            sprite.set("flipY", true);
        }
        if (order_ != 0) {
            sprite.set("order", order_);
        }
        return component(idFor("object", id, "sprite"), "SpriteRenderer", std::move(sprite),
                         around.visible && flagIn(source, "visible", true));
    }

    // --- Prefabs ---

    Result<const PrefabScripts*> scriptsOf(const std::string& path) {
        if (const auto known = prefabs_.find(path); known != prefabs_.end()) {
            return &known->second;
        }
        const labrador::AssetEntry* entry = entryOf(path);
        if (!entry || entry->importer != "prefab") {
            return Error(ErrorCode::NotFound, std::format("there is no prefab {}", path));
        }
        labrador::AssetManager& assets = document_.engine().assets();
        MUTT_TRY(corgi::checkNesting(assets, prefab_, assets.load<corgi::PrefabAsset>(path, "the import of a map")));
        PrefabScripts result{.world = document_.engine().createWorld(corgi::WorldMode::Edit), .scripts = {},
                             .reference = referenceTo(*entry)};
        MUTT_TRY_ASSIGN(const std::string text, assets.readText(path));
        MUTT_TRY(result.world->loadPrefabText(text, path));
        for (const corgi::Component* part : result.world->scene().roots().front()->allComponents()) {
            if (const collie::TypeInfo* own = part->ownProperties()) {
                result.scripts.push_back({part->fileId().toString(), own});
            }
        }
        return &prefabs_.emplace(path, std::move(result)).first->second;
    }

    Result<Object> instanceOf(const std::string& path, const std::vector<GivenProperty>& properties) {
        MUTT_TRY_ASSIGN(const PrefabScripts* prefab, scriptsOf(path));
        Array overrides;
        for (const GivenProperty& property : properties) {
            bool isUsed = false;
            for (const auto& [component, own] : prefab->scripts) {
                const collie::Property* declared = own->findProperty(property.name);
                const auto value = declared ? valueFor(declared->type.kind, property) : std::nullopt;
                if (!value) {
                    continue;
                }
                isUsed = true;
                Object change;
                change.set("target", Array());
                change.set("component", component);
                change.set("property", "properties." + property.name);
                change.set("value", *value);
                overrides.emplace_back(std::move(change));
            }
            if (!isUsed) {
                leftOut_.insert(std::format("the property \"{}\" for {}, whose scripts have none that fits", property.name,
                                            path));
            }
        }
        Object result;
        result.set("asset", prefab->reference);
        result.set("overrides", std::move(overrides));
        return result;
    }

    // The value for a property that a script declares. Empty if it has another type.
    std::optional<Value> valueFor(collie::Kind kind, const GivenProperty& given) const {
        using collie::Kind;
        const bool isText = given.type == "string" || given.type == "file";
        switch (kind) {
            case Kind::Bool: return given.type == "bool" ? std::optional(given.value) : std::nullopt;
            case Kind::Int32:
            case Kind::Int64: return given.value.asInt() && given.type != "object" ? std::optional(given.value) : std::nullopt;
            case Kind::Float:
            case Kind::Double: return given.value.isNumber() && given.type != "object" ? std::optional(given.value) : std::nullopt;
            case Kind::String: return isText ? std::optional(given.value) : std::nullopt;
            case Kind::Color: return given.type == "color" ? std::optional(given.value) : std::nullopt;
            case Kind::Object: return given.type == "object" ? objectReference(given.value) : std::nullopt;
            case Kind::Asset: {
                const labrador::AssetEntry* entry = isText ? entryOf(*given.value.asString()) : nullptr;
                return entry ? std::optional(referenceTo(*entry)) : std::nullopt;
            }
            default: return std::nullopt;
        }
    }

    const Document& document_;
    const newfoundland::FileSystem& files_;
    const std::string& project_;
    std::string mapFile_;
    std::string folder_;  // in the project
    std::string prefab_;
    float unit_;

    dalmatian::PixelSize tile_{};
    bool infinite_ = false;
    int width_ = 0;
    int height_ = 0;  // 0 for an infinite map, whose origin is that of Tiled
    std::vector<SourceTileset> tilesets_;
    Value tilesetReference_;
    int firstNumber_ = 1;  // the number in the map of what is tile 0 in the tileset
    int order_ = 0;
    std::map<std::int64_t, std::string> objectIds_;
    std::map<std::string, PrefabScripts> prefabs_;
    Array objects_;

    std::vector<TiledOutput> outputs_;
    std::set<std::string> leftOut_;
};

}  // namespace

Result<TiledPlan> planTiledImport(const Document& document, const std::string& mapFile, const std::string& prefab) {
    return Importer(document, mapFile, prefab).plan();
}

Result<void> importTiledMap(Document& document, const TiledPlan& plan) {
    const newfoundland::FileSystem& files = document.engine().assets().files();
    const std::string& project = document.engine().project().folder;
    const auto full = [&](const std::string& path) { return joinPath(project, path); };
    const std::string staging = ".mutt-cache/trash/" + newTrashName();
    Command command{.name = "Import " + nameOf(plan.prefab)};
    const std::vector<TiledOutput>& outputs = *plan.outputs;
    for (std::size_t i = 0; i < outputs.size(); ++i) {
        const TiledOutput& output = outputs[i];
        const std::string target = output.path.substr(root.size());
        const std::string meta = labrador::metaText(output.entry);
        const bool exists = files.isFile(full(target));
        if (exists && !output.isImage) {
            const auto change = [&](const std::string& path, const std::string& after) -> Result<void> {
                MUTT_TRY_ASSIGN(std::string before, files.readText(full(path)));
                if (before != after) {
                    command.texts.push_back({path, std::move(before), after});
                }
                return {};
            };
            MUTT_TRY(change(target, output.content));
            MUTT_TRY(change(target + ".meta", meta));
            continue;
        }
        if (exists) {
            MUTT_TRY_ASSIGN(const auto now, files.read(full(target)));
            if (std::string_view(reinterpret_cast<const char*>(now.data()), now.size()) == output.content) {
                continue;
            }
            command.moves.push_back({target, joinPath(joinPath(staging, std::format("old {}", i)), nameOf(target))});
        }
        const std::string folder = joinPath(staging, std::format("new {}", i));
        const std::string staged = joinPath(folder, nameOf(target));
        MUTT_TRY(files.createFolder(full(folder)));
        MUTT_TRY(files.writeAtomic(full(staged), std::string_view(output.content)));
        MUTT_TRY(files.writeAtomic(full(staged + ".meta"), std::string_view(meta)));
        command.moves.push_back({staged, target});
    }
    return document.changeFiles(std::move(command));
}

std::string prefabForMap(const std::string& mapFile, const std::string& folder) {
    std::string path = mapFile;
    std::ranges::replace(path, '\\', '/');
    return pathIn(folder, fileNameFor(stemOf(path), "map") + ".prefab");
}

std::string mapOfPrefab(const Document& document, const std::string& prefab) {
    const labrador::AssetEntry* entry = document.engine().assets().index().find(prefab);
    const std::string source = entry && entry->importer == "prefab" ? entry->origin.file : std::string();
    return source.empty() ? source : resolve(document.engine().project().folder, source);
}

}  // namespace mutt::shepherd
