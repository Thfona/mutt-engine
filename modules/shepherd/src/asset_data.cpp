#include "mutt/shepherd/asset_data.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <span>
#include <type_traits>

#include "mutt/dalmatian/material.h"
#include "mutt/engine/engine.h"
#include "mutt/papillon/localization.h"
#include "mutt/shepherd/asset_commands.h"

namespace mutt::shepherd {
namespace {

using collie::Array;
using collie::Object;
using collie::Value;

std::string relative(const std::string& path) { return path.substr(std::string_view("res://").size()); }

Result<std::string> readFile(const Document& document, const std::string& path) {
    return document.engine().assets().files().readText(
        newfoundland::joinPath(document.engine().project().folder, relative(path)));
}

Value referenceValue(const collie::AssetReference& reference) {
    Object object;
    if (reference.id) {
        object.set("$asset", reference.id.toString());
    }
    if (!reference.path.empty()) {
        object.set("path", reference.path);
    }
    return object;
}

template <class Loader>
auto decode(const std::string& text) {
    if constexpr (std::is_default_constructible_v<Loader>) {
        return Loader().decode(std::as_bytes(std::span(text)), Value());
    } else {
        dalmatian::NullGpuDevice gpu;  // only needed for what comes after reading
        return Loader(gpu).decode(std::as_bytes(std::span(text)), Value());
    }
}

// Refuses content that the engine would not load.
template <class Loader>
Result<void> writeFile(Document& document, const std::string& path, std::string name, const std::string& before,
                       Object data) {
    MUTT_TRY_ASSIGN(std::string after, collie::write(std::move(data)));
    if (after == before) {
        return {};
    }
    if (const auto decoded = decode<Loader>(after); !decoded) {
        return decoded.error();
    }
    Command command{.name = std::move(name)};
    command.texts.push_back({relative(path), before, std::move(after)});
    return document.changeFiles(std::move(command));
}

// The entries of a file that this editor does not know are kept.
Result<Object> entriesOf(const std::string& text) {
    MUTT_TRY_ASSIGN(Value value, collie::parse(text));
    if (Object* object = value.asObject()) {
        return std::move(*object);
    }
    return Error(ErrorCode::InvalidData, "the file must be an object");
}

float cross(Vec2 a, Vec2 b, Vec2 c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); }

}  // namespace

Result<collie::AssetReference> referenceTo(const Document& document, const std::string& path) {
    const labrador::AssetEntry* entry = document.engine().assets().index().find(path);
    if (!entry) {
        return Error(ErrorCode::NotFound, "there is no asset " + path);
    }
    return collie::AssetReference{entry->id, entry->path};
}

std::string currentPath(const Document& document, const collie::AssetReference& reference) {
    const labrador::AssetEntry* entry =
        reference.id ? document.engine().assets().index().find(reference.id) : nullptr;
    return entry ? entry->path : reference.path;
}

// --- Tilesets ----------------------------------------------------------------------------------------------------

Result<TilesetData> readTileset(const Document& document, const std::string& path) {
    MUTT_TRY_ASSIGN(const std::string text, readFile(document, path));
    return decode<dachshund::TilesetLoader>(text);
}

Result<void> changeTileset(Document& document, const std::string& path, std::string name, const TilesetData& data) {
    MUTT_TRY_ASSIGN(const std::string before, readFile(document, path));
    MUTT_TRY_ASSIGN(Object file, entriesOf(before));
    file.set("texture", referenceValue(data.texture));
    file.set("tileSize", Array{data.tileSize.width, data.tileSize.height});
    const auto setOrLeaveOut = [&](const char* key, int value) {
        if (value != 0) {
            file.set(key, value);
        } else {
            file.erase(key);
        }
    };
    setOrLeaveOut("margin", data.margin);
    setOrLeaveOut("spacing", data.spacing);
    Object tiles;
    for (const auto& [number, tile] : data.tiles) {
        Object entry;
        if (tile.collision == dachshund::Tile::Collision::Full) {
            entry.set("collision", "full");
        } else if (tile.collision == dachshund::Tile::Collision::Polygon) {
            Array points;
            for (const Vec2 point : tile.polygon) {
                points.emplace_back(Array{point.x, point.y});
            }
            entry.set("collision", std::move(points));
        }
        if (tile.oneWay) {
            entry.set("oneWay", true);
        }
        if (!tile.properties.empty()) {
            Object properties;
            for (const auto& [key, value] : tile.properties) {
                properties.set(key, value);
            }
            entry.set("properties", std::move(properties));
        }
        if (entry.empty()) {
            continue;
        }
        tiles.set(std::to_string(number), std::move(entry));
    }
    file.set("tiles", std::move(tiles));
    return writeFile<dachshund::TilesetLoader>(document, path, std::move(name), before, std::move(file));
}

Result<void> setCollision(Document& document, const std::string& path, const std::vector<int>& tiles,
                          const dachshund::Tile& collision) {
    MUTT_TRY_ASSIGN(TilesetData data, readTileset(document, path));
    for (const int tile : tiles) {
        data.tiles[tile].collision = collision.collision;
        data.tiles[tile].polygon = collision.polygon;
        data.tiles[tile].oneWay = collision.oneWay;
    }
    return changeTileset(document, path, "Change Collision", data);
}

Result<void> setTileProperty(Document& document, const std::string& path, int tile, const std::string& name,
                             std::optional<collie::Value> value) {
    if (name.empty()) {
        return Error(ErrorCode::InvalidArgument, "a property needs a name");
    }
    MUTT_TRY_ASSIGN(TilesetData data, readTileset(document, path));
    if (value) {
        data.tiles[tile].properties.insert_or_assign(name, *std::move(value));
    } else {
        data.tiles[tile].properties.erase(name);
    }
    return changeTileset(document, path, "Change Tile Property", data);
}

std::optional<std::vector<Vec2>> collisionShape(std::vector<Vec2> points) {
    std::ranges::sort(points, [](Vec2 a, Vec2 b) { return a.x != b.x ? a.x < b.x : a.y < b.y; });
    const auto repeated = std::ranges::unique(points);
    points.erase(repeated.begin(), repeated.end());
    if (points.size() < 3) {
        return points;
    }
    std::vector<Vec2> shape;
    // First the lower side from left to right, and then the upper one back.
    const auto addSide = [&](auto begin, auto end) {
        const std::size_t first = shape.size();
        for (auto it = begin; it != end; ++it) {
            while (shape.size() >= first + 2 && cross(shape[shape.size() - 2], shape.back(), *it) <= 0.0f) {
                shape.pop_back();
            }
            shape.push_back(*it);
        }
        shape.pop_back();  // the next side starts there
    };
    addSide(points.begin(), points.end());
    addSide(points.rbegin(), points.rend());
    if (shape.size() > 8) {
        return std::nullopt;
    }
    return shape;
}

// --- Clips -------------------------------------------------------------------------------------------------------

Result<ClipData> readClip(const Document& document, const std::string& path) {
    MUTT_TRY_ASSIGN(const std::string text, readFile(document, path));
    MUTT_TRY_ASSIGN(const poodle::Clip::Decoded decoded, decode<poodle::ClipLoader>(text));
    MUTT_TRY_ASSIGN(const Object file, entriesOf(text));
    ClipData data{.texture = decoded.texture, .loop = decoded.loop, .frames = {}};
    // From the text, because the times that the engine adds up are not exact.
    const Array& frames = *file.find("frames")->asArray();
    for (std::size_t i = 0; i < decoded.frames.size(); ++i) {
        data.frames.push_back({decoded.frames[i].region, frames[i].asObject()->find("duration")->number(),
                               decoded.frames[i].event});
    }
    return data;
}

Result<void> changeClip(Document& document, const std::string& path, std::string name, const ClipData& data) {
    MUTT_TRY_ASSIGN(const std::string before, readFile(document, path));
    MUTT_TRY_ASSIGN(Object file, entriesOf(before));
    file.set("texture", referenceValue(data.texture));
    file.set("loop", data.loop);
    Array frames;
    // Whole numbers of pixels are written without a decimal point, like those of a new clip.
    const auto number = [](float value) -> Value {
        return value == std::floor(value) ? Value(static_cast<std::int64_t>(value)) : Value(value);
    };
    for (const ClipData::Frame& frame : data.frames) {
        Object entry;
        const Rect& region = frame.region;
        entry.set("region", Array{number(region.x), number(region.y), number(region.width), number(region.height)});
        entry.set("duration", frame.duration);
        if (!frame.event.empty()) {
            entry.set("event", frame.event);
        }
        frames.emplace_back(std::move(entry));
    }
    file.set("frames", std::move(frames));
    return writeFile<poodle::ClipLoader>(document, path, std::move(name), before, std::move(file));
}

std::vector<Rect> cutImage(dalmatian::PixelSize image, dalmatian::PixelSize part) {
    std::vector<Rect> parts;
    if (part.width < 1 || part.height < 1) {
        return parts;
    }
    for (int y = 0; y + part.height <= image.height; y += part.height) {
        for (int x = 0; x + part.width <= image.width; x += part.width) {
            parts.push_back({static_cast<float>(x), static_cast<float>(y), static_cast<float>(part.width),
                             static_cast<float>(part.height)});
        }
    }
    return parts;
}

std::size_t moveFrames(std::vector<ClipData::Frame>& frames, const std::vector<std::size_t>& moved,
                       std::size_t target) {
    std::vector<ClipData::Frame> taken;
    std::vector<ClipData::Frame> rest;
    std::size_t place = 0;
    for (std::size_t i = 0; i < frames.size(); ++i) {
        if (std::ranges::binary_search(moved, i)) {
            taken.push_back(frames[i]);
        } else {
            place += i < target ? 1 : 0;
            rest.push_back(frames[i]);
        }
    }
    rest.insert(rest.begin() + static_cast<std::ptrdiff_t>(place), taken.begin(), taken.end());
    frames = std::move(rest);
    return place;
}

std::size_t frameAt(const ClipData& clip, double time) {
    double length = 0.0;
    for (const ClipData::Frame& frame : clip.frames) {
        length += frame.duration;
    }
    if (clip.loop && length > 0.0) {
        time = std::fmod(time, length);
    }
    double end = 0.0;
    for (std::size_t i = 0; i < clip.frames.size(); ++i) {
        end += clip.frames[i].duration;
        if (time < end) {
            return i;
        }
    }
    return clip.frames.empty() ? 0 : clip.frames.size() - 1;
}

// --- Animation states ---------------------------------------------------------------------------------------------

namespace {

using Kind = poodle::AnimationStates::Parameter::Kind;
using Condition = poodle::AnimationStates::Condition;

Value valueOf(Kind kind, double value) {
    if (kind == Kind::Bool) {
        return value != 0.0;
    }
    if (kind == Kind::Trigger) {
        return "trigger";
    }
    // Whole numbers are written without a decimal point.
    const bool whole = value == std::floor(value) && std::abs(value) < 1e9;
    return whole ? Value(static_cast<std::int64_t>(value)) : Value(value);
}

}  // namespace

Result<StatesData> readStates(const Document& document, const std::string& path) {
    MUTT_TRY_ASSIGN(const std::string text, readFile(document, path));
    return decode<poodle::StatesLoader>(text);
}

Result<void> changeStates(Document& document, const std::string& path, std::string name, const StatesData& data) {
    // Two with one name would become one in the file.
    const auto check = [](const auto& list, const char* what) -> Result<void> {
        for (auto it = list.begin(); it != list.end(); ++it) {
            if (it->name.empty()) {
                return Error(ErrorCode::InvalidArgument, std::format("a {} needs a name", what));
            }
            if (std::any_of(list.begin(), it, [&](const auto& other) { return other.name == it->name; })) {
                return Error(ErrorCode::AlreadyExists, std::format("there is already a {} \"{}\"", what, it->name));
            }
        }
        return {};
    };
    MUTT_TRY(check(data.parameters, "parameter"));
    MUTT_TRY(check(data.states, "state"));
    MUTT_TRY_ASSIGN(const std::string before, readFile(document, path));
    MUTT_TRY_ASSIGN(Object file, entriesOf(before));
    Object parameters;
    for (const auto& parameter : data.parameters) {
        parameters.set(parameter.name, valueOf(parameter.kind, parameter.value));
    }
    file.set("parameters", std::move(parameters));
    file.set("start", data.states[data.start].name);
    Object states;
    for (const auto& state : data.states) {
        Object entry;
        entry.set("clip", referenceValue(state.clipReference));
        if (state.speedFrom) {
            entry.set("speedFrom", data.parameters[*state.speedFrom].name);
        }
        states.set(state.name, std::move(entry));
    }
    file.set("states", std::move(states));
    Array transitions;
    constexpr const char* tests[] = {"==", "!=", "<", "<=", ">", ">="};  // in the order of Test
    for (const auto& transition : data.transitions) {
        Object entry;
        entry.set("from", transition.from ? data.states[*transition.from].name : std::string("*"));
        entry.set("to", data.states[transition.to].name);
        if (!transition.when.empty()) {
            Array when;
            for (const Condition& condition : transition.when) {
                const auto& parameter = data.parameters[condition.parameter];
                Array parts{parameter.name};
                if (parameter.kind != Kind::Trigger) {
                    parts.emplace_back(tests[static_cast<std::size_t>(condition.test)]);
                    parts.push_back(valueOf(parameter.kind, condition.value));
                }
                when.emplace_back(std::move(parts));
            }
            entry.set("when", std::move(when));
        }
        if (transition.atEnd) {
            entry.set("atEnd", true);
        }
        transitions.emplace_back(std::move(entry));
    }
    file.set("transitions", std::move(transitions));
    return writeFile<poodle::StatesLoader>(document, path, std::move(name), before, std::move(file));
}

Result<void> removeParameter(StatesData& data, std::size_t removed) {
    const auto uses = [&](const Condition& condition) { return condition.parameter == removed; };
    if (std::ranges::any_of(data.states, [&](const auto& state) { return state.speedFrom == removed; }) ||
        std::ranges::any_of(data.transitions,
                            [&](const auto& transition) { return std::ranges::any_of(transition.when, uses); })) {
        return Error(ErrorCode::InvalidArgument,
                     std::format("\"{}\" is still used by a state or a transition", data.parameters[removed].name));
    }
    data.parameters.erase(data.parameters.begin() + static_cast<std::ptrdiff_t>(removed));
    for (auto& state : data.states) {
        if (state.speedFrom && *state.speedFrom > removed) {
            --*state.speedFrom;
        }
    }
    for (auto& transition : data.transitions) {
        for (Condition& condition : transition.when) {
            condition.parameter -= condition.parameter > removed ? 1 : 0;
        }
    }
    return {};
}

void setParameterKind(StatesData& data, std::size_t changed, Kind kind) {
    auto& parameter = data.parameters[changed];
    if (parameter.kind == kind) {
        return;
    }
    parameter.kind = kind;
    parameter.value = 0.0;
    for (auto& state : data.states) {
        if (state.speedFrom == changed && kind != Kind::Number) {
            state.speedFrom.reset();
        }
    }
    for (auto& transition : data.transitions) {
        for (Condition& condition : transition.when) {
            if (condition.parameter == changed) {
                condition.test = Condition::Test::Equal;
                condition.value = kind == Kind::Number ? 0.0 : 1.0;
            }
        }
    }
}

Result<void> removeState(StatesData& data, std::size_t removed) {
    if (data.states.size() <= 1) {
        return Error(ErrorCode::InvalidArgument, "the last state cannot be removed");
    }
    data.states.erase(data.states.begin() + static_cast<std::ptrdiff_t>(removed));
    std::erase_if(data.transitions,
                  [&](const auto& transition) { return transition.from == removed || transition.to == removed; });
    for (auto& transition : data.transitions) {
        if (transition.from && *transition.from > removed) {
            --*transition.from;
        }
        transition.to -= transition.to > removed ? 1 : 0;
    }
    data.start = data.start == removed ? 0 : data.start - (data.start > removed ? 1 : 0);
    return {};
}

// --- Texts -------------------------------------------------------------------------------------------------------

namespace {

// The files of all languages, which are changed together.
struct TextFiles {
    struct File {
        std::string path;
        std::string before;
        Object data{};
        Object strings{};
    };
    std::vector<File> files{};

    static Result<TextFiles> read(const Document& document, const std::vector<std::string>& paths) {
        TextFiles result;
        for (const std::string& path : paths) {
            if (std::ranges::find(result.files, path, &File::path) != result.files.end()) {
                continue;  // two languages can share a file
            }
            MUTT_TRY_ASSIGN(std::string text, readFile(document, path));
            MUTT_TRY_ASSIGN(Object data, entriesOf(text));
            const Value* strings = data.find("strings");
            if (!strings || !strings->asObject()) {
                return Error(ErrorCode::InvalidData, path + " has no texts");
            }
            Object content = *strings->asObject();
            result.files.push_back({path, std::move(text), std::move(data), std::move(content)});
        }
        return result;
    }
    bool contains(const std::string& key) const {
        return std::ranges::any_of(files, [&](const File& file) { return file.strings.contains(key); });
    }
    Result<void> write(Document& document, std::string name) {
        Command command{.name = std::move(name)};
        for (File& file : files) {
            file.data.set("strings", std::move(file.strings));
            MUTT_TRY_ASSIGN(std::string after, collie::write(std::move(file.data)));
            if (after == file.before) {
                continue;
            }
            if (const auto decoded = decode<papillon::StringTableLoader>(after); !decoded) {
                return decoded.error();
            }
            command.texts.push_back({relative(file.path), std::move(file.before), std::move(after)});
        }
        return document.changeFiles(std::move(command));
    }
};

Result<void> checkNewKey(const TextFiles& files, const std::string& key) {
    if (key.empty()) {
        return Error(ErrorCode::InvalidArgument, "a text needs a key");
    }
    if (files.contains(key)) {
        return Error(ErrorCode::AlreadyExists, std::format("there is already a text \"{}\"", key));
    }
    return {};
}

}  // namespace

Result<void> changeText(Document& document, const std::vector<std::string>& paths, const std::string& path,
                        const std::string& key, const std::string& text) {
    MUTT_TRY_ASSIGN(TextFiles files, TextFiles::read(document, paths));
    const auto file = std::ranges::find(files.files, path, &TextFiles::File::path);
    if (file == files.files.end()) {
        return Error(ErrorCode::NotFound, "there is no file " + path);
    }
    if (text.empty()) {
        file->strings.erase(key);
    }
    if (!text.empty() || !files.contains(key)) {
        file->strings.set(key, text);
    }
    return files.write(document, "Change Text");
}

Result<void> addText(Document& document, const std::vector<std::string>& paths, const std::string& key) {
    MUTT_TRY_ASSIGN(TextFiles files, TextFiles::read(document, paths));
    MUTT_TRY(checkNewKey(files, key));
    if (files.files.empty()) {
        return Error(ErrorCode::InvalidArgument, "there is no file for the text");
    }
    files.files.front().strings.set(key, "");
    return files.write(document, "Add Text");
}

Result<void> renameText(Document& document, const std::vector<std::string>& paths, const std::string& from,
                        const std::string& to) {
    MUTT_TRY_ASSIGN(TextFiles files, TextFiles::read(document, paths));
    if (from == to) {
        return {};
    }
    MUTT_TRY(checkNewKey(files, to));
    for (TextFiles::File& file : files.files) {
        Object renamed;
        for (const auto& [key, text] : file.strings) {
            renamed.set(key == from ? to : key, text);
        }
        file.strings = std::move(renamed);
    }
    return files.write(document, "Rename Text");
}

Result<void> removeText(Document& document, const std::vector<std::string>& paths, const std::string& key) {
    MUTT_TRY_ASSIGN(TextFiles files, TextFiles::read(document, paths));
    for (TextFiles::File& file : files.files) {
        file.strings.erase(key);
    }
    return files.write(document, "Remove Text");
}

// --- Materials ---------------------------------------------------------------------------------------------------

namespace {

using collie::PropertyType;

const collie::TypeInfo& blendType() {
    static const collie::TypeInfo type = [] {
        collie::TypeInfo made;
        made.name = "Blend";
        made.kind = collie::TypeKind::Enum;
        made.enumerators = {{"normal", 0}, {"add", 1}};
        return made;
    }();
    return type;
}

bool soundsLikeColor(std::string name) {
    std::ranges::transform(name, name.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    return name.find("color") != std::string::npos || name.find("colour") != std::string::npos;
}

// A shader does not say what its numbers mean, so the file and the name decide what is a colour.
collie::Property propertyFor(const dalmatian::ShaderValue& input, const Value* stored) {
    collie::Property property;
    property.name = "values." + input.name;
    property.label = collie::labelFor(input.name);
    const bool isColor = input.components >= 3 && (stored ? stored->asString() != nullptr : soundsLikeColor(input.name));
    if (isColor) {
        // Without a colour, all numbers are 0. This is not black, because its alpha is 0 as well.
        property.type = {.kind = collie::Kind::Color, .optional = true};
    } else if (input.components == 1) {
        property.type = {.kind = collie::Kind::Float};
        property.defaultValue = 0.0;
    } else if (input.components == 2) {
        property.type = {.kind = collie::Kind::Vec2};
        property.defaultValue = Vec2{};
    } else {
        const auto count = static_cast<std::size_t>(input.components);
        property.type = {.kind = collie::Kind::Array};
        property.type.element = std::make_shared<const PropertyType>(PropertyType{.kind = collie::Kind::Float});
        property.type.parts = {"X", "Y", "Z", "W"};
        property.type.parts.resize(count);
        property.defaultValue = collie::VarList(count, collie::Var(0.0));
    }
    return property;
}

collie::Property assetProperty(std::string name, std::string label, const char* type) {
    collie::Property property;
    property.name = std::move(name);
    property.label = std::move(label);
    property.type = {.kind = collie::Kind::Asset, .assetType = type};
    return property;
}

constexpr std::array groups{"values", "textures"};

}  // namespace

Result<MaterialForm> readMaterial(const Document& document, const std::string& path) {
    MUTT_TRY_ASSIGN(const std::string text, readFile(document, path));
    MUTT_TRY_ASSIGN(const Object file, entriesOf(text));
    MUTT_TRY_ASSIGN(const auto decoded, decode<dalmatian::MaterialLoader>(text));
    MaterialForm form;
    for (const char* name : {"shader", "blend"}) {
        if (const Value* value = file.find(name)) {
            form.data.set(name, *value);
        }
    }
    for (const char* group : groups) {
        const Value* value = file.find(group);
        if (const Object* entries = value ? value->asObject() : nullptr) {
            for (const auto& [name, entry] : *entries) {
                form.data.set(std::format("{}.{}", group, name), entry);
            }
        }
    }
    form.type.name = "Material";
    form.type.properties.push_back(assetProperty("shader", "Shader", dalmatian::Shader::assetTypeName));
    collie::Property blend;
    blend.name = "blend";
    blend.label = "Blend";
    blend.tooltip = "Whether it covers what is behind, or adds its light to it";
    blend.type = {.kind = collie::Kind::Enum, .type = &blendType()};
    blend.defaultValue = std::string("normal");
    form.type.properties.push_back(std::move(blend));
    const auto shader = document.engine().assets().load<dalmatian::Shader>(decoded.shader, "the editor");
    if (shader) {
        form.hasInputs = true;
        for (const dalmatian::ShaderValue& input : shader->inputs().values) {
            form.type.properties.push_back(propertyFor(input, form.data.find("values." + input.name)));
        }
        for (const std::string& name : shader->inputs().textures) {
            form.type.properties.push_back(
                assetProperty("textures." + name, collie::labelFor(name), dalmatian::Texture::assetTypeName));
        }
    }
    return form;
}

Result<void> changeMaterial(Document& document, const std::string& path, const Object& data) {
    MUTT_TRY_ASSIGN(const std::string before, readFile(document, path));
    MUTT_TRY_ASSIGN(Object file, entriesOf(before));
    const Value* shader = data.find("shader");
    if (!shader || shader->isNull()) {
        return Error(ErrorCode::InvalidArgument, "a material needs a shader");
    }
    // Compared by what they refer to, because a file can leave out the ID.
    MUTT_TRY_ASSIGN(const collie::AssetReference reference, collie::readAssetReference(*shader));
    dalmatian::ShaderInputs inputs;
    bool isOther = false;
    if (const Value* old = file.find("shader"); !old || *old != *shader) {
        if (const auto loaded = document.engine().assets().load<dalmatian::Shader>(reference, "the editor")) {
            inputs = loaded->inputs();
            isOther = true;
        }
    }
    file.set("shader", *shader);
    if (const Value* blend = data.find("blend")) {
        file.set("blend", *blend);
    } else {
        file.erase("blend");
    }
    for (const std::string group : groups) {
        Object entries;
        for (const auto& [key, value] : data) {
            if (!key.starts_with(group + ".")) {
                continue;
            }
            const std::string name = key.substr(group.size() + 1);
            const bool known = group == "values" ? inputs.find(name) != nullptr
                                                 : std::ranges::find(inputs.textures, name) != inputs.textures.end();
            if (!isOther || known) {
                entries.set(name, value);
            }
        }
        if (entries.empty()) {
            file.erase(group);
        } else {
            file.set(group, std::move(entries));
        }
    }
    return writeFile<dalmatian::MaterialLoader>(document, path, "Change " + nameOf(path), before, std::move(file));
}

}  // namespace mutt::shepherd
