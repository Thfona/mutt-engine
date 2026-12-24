#include "mutt/shepherd/asset_data.h"

#include <cmath>
#include <map>

#include "headless_editor.h"
#include "mutt/dalmatian/image.h"
#include "mutt/dalmatian/material.h"
#include "mutt/papillon/localization.h"
#include "mutt/shepherd/asset_commands.h"
#include "mutt/shepherd/tile_tools.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;
using dachshund::Tile;

namespace {

constexpr const char* tileset = "res://some.tileset";
constexpr const char* clip = "res://walk.anim";

struct Files : HeadlessEditor {
    Files()
        : HeadlessEditor({.files = [] {
              const dalmatian::Image image{{64, 32},
                                           std::vector<std::byte>(std::size_t{64} * 32 * 4, std::byte{255})};
              const auto png = dalmatian::encodePng(image);
              return std::map<std::string, std::string>{
                  {"tiles.png", std::string(reinterpret_cast<const char*>(png->data()), png->size())}};
          }()}) {
        document.create();
        REQUIRE(createTileset(document, "res://", "some", "res://tiles.png", {16, 16}).ok());
        REQUIRE(createClip(document, "res://", "walk", "res://tiles.png", {16, 16}).ok());
    }
    std::string read(const char* path) {
        return engine.platform().files().readText(newfoundland::joinPath(engine.projectFolder(), path + 6)).value();
    }
};

}  // namespace

TEST_CASE("solid tiles take effect in the open scene at once, and can be undone") {
    Files f;
    const auto layer = addTilemap(f.document, tileset, {});
    REQUIRE(layer.ok());
    dachshund::Tilemap& map = *findTilemap(f.document, layer->object, layer->component);
    TileStroke stroke(f.document, *layer, TileTool::Rectangle, {1, 1, {5}}, {0, 0}, {});
    stroke.moveTo({3, 1});
    REQUIRE(stroke.commit().ok());
    const auto shapes = [&] {
        map.updateTileset();
        return map.shapes().size();
    };
    CHECK(shapes() == 0);
    const std::string before = f.read(tileset);

    REQUIRE(setCollision(f.document, tileset, {5, 2}, {.collision = Tile::Collision::Full}).ok());
    CHECK(shapes() == 1);
    CHECK(readTileset(f.document, tileset)->tiles.size() == 2);
    REQUIRE(setCollision(f.document, tileset, {5}, {Tile::Collision::Polygon, {{0, 0}, {16, 0}, {16, 8.5f}}}).ok());
    CHECK(shapes() == 8);

    REQUIRE(f.document.undo().ok());
    CHECK(shapes() == 1);
    REQUIRE(f.document.undo().ok());
    CHECK(shapes() == 0);
    CHECK(f.read(tileset) == before);
}

TEST_CASE("a tileset that the engine would not load is not written") {
    Files f;
    const std::string before = f.read(tileset);
    const std::size_t commands = f.document.history().commandCount();
    CHECK_FALSE(setCollision(f.document, tileset, {1}, {Tile::Collision::Polygon, {{0, 0}, {40, 0}, {0, 8}}}).ok());
    TilesetData data = *readTileset(f.document, tileset);
    data.tileSize = {0, 16};
    CHECK_FALSE(changeTileset(f.document, tileset, "Change", data).ok());
    CHECK(f.read(tileset) == before);
    CHECK(f.document.history().commandCount() == commands);
}

TEST_CASE("a change without a difference is no undo step") {
    Files f;
    const std::size_t commands = f.document.history().commandCount();
    REQUIRE(changeTileset(f.document, tileset, "Change", *readTileset(f.document, tileset)).ok());
    REQUIRE(changeClip(f.document, clip, "Change", *readClip(f.document, clip)).ok());
    REQUIRE(setCollision(f.document, tileset, {3}, {}).ok());
    CHECK(f.document.history().commandCount() == commands);
}

TEST_CASE("the points of a collision shape are put in order, and those inside are dropped") {
    const auto shape = collisionShape({{16, 16}, {0, 0}, {8, 4}, {16, 0}, {16, 8}, {0, 0}});
    REQUIRE(shape);
    CHECK(*shape == std::vector<Vec2>{{0, 0}, {16, 0}, {16, 16}});
    CHECK(collisionShape({{0, 0}, {4, 4}, {8, 8}})->size() < 3);
    CHECK(collisionShape({})->empty());
    std::vector<Vec2> circle;
    for (int i = 0; i < 9; ++i) {
        const float angle = toRadians(40.0f * static_cast<float>(i));
        circle.push_back({8 + 8 * std::cos(angle), 8 + 8 * std::sin(angle)});
    }
    CHECK_FALSE(collisionShape(circle));
}

TEST_CASE("frames of a clip are changed and moved") {
    Files f;
    ClipData data = *readClip(f.document, clip);
    REQUIRE(data.frames.size() == 8);
    CHECK(data.loop);
    CHECK(data.frames[5] == ClipData::Frame{{16, 16, 16, 16}, 0.1});
    const std::string before = f.read(clip);

    data.frames.resize(3);
    data.frames[1].duration = 0.25;
    data.loop = false;
    CHECK(moveFrames(data.frames, {0, 1}, 3) == 1);
    REQUIRE(changeClip(f.document, clip, "Change walk.anim", data).ok());

    const ClipData changed = *readClip(f.document, clip);
    REQUIRE(changed.frames.size() == 3);
    CHECK(changed.frames[0].region.x == 32);
    CHECK(changed.frames[2].duration == 0.25);
    CHECK_FALSE(changed.loop);
    REQUIRE(f.document.undo().ok());
    CHECK(f.read(clip) == before);

    data.frames.clear();
    CHECK_FALSE(changeClip(f.document, clip, "Change", data).ok());
}

TEST_CASE("frames keep their order when they are moved") {
    const auto moved = [](std::vector<std::size_t> which, std::size_t target) {
        std::vector<ClipData::Frame> frames;
        for (int i = 0; i < 5; ++i) {
            frames.push_back({{static_cast<float>(i), 0, 1, 1}, 0.1});
        }
        moveFrames(frames, which, target);
        std::string text;
        for (const auto& frame : frames) {
            text += static_cast<char>('0' + static_cast<int>(frame.region.x));
        }
        return text;
    };
    CHECK(moved({3}, 0) == "30124");
    CHECK(moved({0}, 5) == "12340");
    CHECK(moved({1, 3}, 3) == "02134");
    CHECK(moved({1}, 1) == "01234");
    CHECK(moved({1}, 2) == "01234");
}

TEST_CASE("the preview shows the frame that the game would show") {
    ClipData data;
    data.frames = {{{}, 0.1}, {{}, 0.3}, {{}, 0.1}};
    CHECK(frameAt(data, 0.0) == 0);
    CHECK(frameAt(data, 0.2) == 1);
    CHECK(frameAt(data, 0.45) == 2);
    CHECK(frameAt(data, 7.0) == 2);
    data.loop = true;
    CHECK(frameAt(data, 0.55) == 0);
    CHECK(frameAt(data, 5.2) == 1);
}

TEST_CASE("an image is cut from its top left, and a rest is left out") {
    const auto parts = cutImage({70, 40}, {32, 16});
    REQUIRE(parts.size() == 4);
    CHECK(parts[3] == Rect{32, 16, 32, 16});
    CHECK(cutImage({70, 40}, {0, 16}).empty());
}

TEST_CASE("the event of a frame is changed, and kept when something else changes") {
    Files f;
    ClipData data = *readClip(f.document, clip);
    data.frames[1].event = "footstep";
    REQUIRE(changeClip(f.document, clip, "Change", data).ok());
    CHECK(readClip(f.document, clip)->frames[1].event == "footstep");

    data = *readClip(f.document, clip);
    data.frames[0].duration = 0.5;
    REQUIRE(changeClip(f.document, clip, "Change", data).ok());
    CHECK(readClip(f.document, clip)->frames[1].event == "footstep");
    CHECK(f.document.engine().assets().load<poodle::Clip>(clip)->frames()[1].event == "footstep");
}

namespace {

constexpr const char* states = "res://dog.states";
using Parameter = poodle::AnimationStates::Parameter;
using Test = poodle::AnimationStates::Condition::Test;

// Three states, of which the last is the start, and three parameters.
StatesData dogStates(Files& f) {
    REQUIRE(createStates(f.document, "res://", "dog", clip).ok());
    StatesData data = *readStates(f.document, states);
    REQUIRE(data.states.size() == 1);
    CHECK(data.states[0].name == "walk");
    data.states.push_back({"jump", data.states[0].clipReference, std::nullopt, {}});
    data.states.push_back({"idle", data.states[0].clipReference, std::nullopt, {}});
    data.start = 2;
    data.parameters = {{"unused", Parameter::Kind::Number, 0.0},
                       {"speed", Parameter::Kind::Number, 1.5},
                       {"grounded", Parameter::Kind::Bool, 1.0},
                       {"attack", Parameter::Kind::Trigger, 0.0}};
    data.states[0].speedFrom = 1;
    data.transitions = {{.from = 2, .to = 0, .when = {{1, Test::Greater, 0.1}, {2, Test::Equal, 1.0}}},
                        {.from = {}, .to = 1, .when = {{3, Test::Equal, 1.0}}},
                        {.from = 1, .to = 2, .when = {}, .atEnd = true}};
    REQUIRE(changeStates(f.document, states, "Change", data).ok());
    return *readStates(f.document, states);
}

}  // namespace

TEST_CASE("animation states are written as they were changed, with undo") {
    Files f;
    const StatesData data = dogStates(f);
    CHECK(data.start == 2);
    CHECK(data.states[0].speedFrom == 1);
    REQUIRE(data.parameters.size() == 4);
    CHECK(data.parameters[1].value == 1.5);
    CHECK(data.parameters[2].kind == Parameter::Kind::Bool);
    CHECK(data.parameters[3].kind == Parameter::Kind::Trigger);
    REQUIRE(data.transitions.size() == 3);
    REQUIRE(data.transitions[0].when.size() == 2);
    CHECK(data.transitions[0].when[0].test == Test::Greater);
    CHECK(data.transitions[0].when[0].value == 0.1);
    CHECK_FALSE(data.transitions[1].from);
    CHECK(data.transitions[2].atEnd);
    REQUIRE(f.document.undo().ok());
    CHECK(readStates(f.document, states)->states.size() == 1);
}

TEST_CASE("states and parameters with the name of another one are refused") {
    Files f;
    StatesData data = dogStates(f);
    data.states[1].name = "walk";
    CHECK_FALSE(changeStates(f.document, states, "Change", data).ok());
    data.states[1].name = "jump";
    data.parameters[0].name = "speed";
    CHECK_FALSE(changeStates(f.document, states, "Change", data).ok());
    CHECK(readStates(f.document, states)->states.size() == 3);
}

TEST_CASE("removing a state removes its transitions, and the others go on working") {
    Files f;
    StatesData data = dogStates(f);
    REQUIRE(removeState(data, 1).ok());
    REQUIRE(data.transitions.size() == 1);
    CHECK(data.states[*data.transitions[0].from].name == "idle");
    CHECK(data.states[data.start].name == "idle");
    REQUIRE(removeState(data, 1).ok());
    CHECK(data.start == 0);
    CHECK_FALSE(removeState(data, 0).ok());
    CHECK(changeStates(f.document, states, "Change", data).ok());
}

TEST_CASE("only a parameter that nothing uses can be removed") {
    Files f;
    StatesData data = dogStates(f);
    CHECK_FALSE(removeParameter(data, 1).ok());
    REQUIRE(removeParameter(data, 0).ok());
    CHECK(data.parameters[*data.states[0].speedFrom].name == "speed");
    CHECK(data.parameters[data.transitions[1].when[0].parameter].name == "attack");
    CHECK(changeStates(f.document, states, "Change", data).ok());
}

TEST_CASE("a parameter of another kind keeps the file valid") {
    Files f;
    StatesData data = dogStates(f);
    setParameterKind(data, 1, Parameter::Kind::Trigger);
    CHECK_FALSE(data.states[0].speedFrom);
    REQUIRE(changeStates(f.document, states, "Change", data).ok());
    data = *readStates(f.document, states);
    setParameterKind(data, 1, Parameter::Kind::Bool);
    CHECK(changeStates(f.document, states, "Change", data).ok());
}

namespace {

struct Materials : Files {
    std::string shader = createShader(document, "res://", "glow", dalmatian::ShaderKind::Sprite).value();
    std::string path = createMaterial(document, "res://", "gold", shader).value();

    void write(const std::string& name, const std::string& text) {
        const std::string file = newfoundland::joinPath(engine.projectFolder(), name);
        REQUIRE(engine.platform().files().writeAtomic(file, std::string_view(text)).ok());
        engine.engine().assets().refresh();
    }
    MaterialForm form() { return readMaterial(document, path).value(); }
    std::vector<std::string> names() {
        std::vector<std::string> result;
        for (const collie::Property& property : form().type.properties) {
            result.push_back(property.name);
        }
        return result;
    }
};
using Names = std::vector<std::string>;

}  // namespace

TEST_CASE("new shaders and materials work as they are") {
    Materials f;
    const auto effect = createShader(f.document, "res://", "fade", dalmatian::ShaderKind::Screen);
    REQUIRE(effect.ok());
    labrador::AssetManager& assets = f.engine.engine().assets();

    CHECK(assets.load<dalmatian::Shader>(f.shader)->inputs().kind == dalmatian::ShaderKind::Sprite);
    CHECK(assets.load<dalmatian::Shader>(*effect)->inputs().kind == dalmatian::ShaderKind::Screen);
    CHECK(assets.load<dalmatian::MaterialAsset>(f.path)->shader());
    CHECK_FALSE(createMaterial(f.document, "res://", "other", "res://tiles.png").ok());
    CHECK(f.engine.log().errorCount() == 0);
}

TEST_CASE("a material shows the inputs of its shader") {
    Materials f;
    f.write("glow.hlsl", R"(#include "mutt/sprite.hlsli"
float amount;
float2 speed;
float3 shift;
float4 rimColor;
Texture2D noise;
float4 shade(Sprite sprite) { return sprite.tint; }
)");

    const MaterialForm form = f.form();

    CHECK(form.hasInputs);
    REQUIRE(f.names() == Names{"shader", "blend", "values.amount", "values.speed", "values.shift", "values.rimColor",
                               "textures.noise"});
    CHECK(form.type.properties[2].type.kind == collie::Kind::Float);
    CHECK(form.type.properties[3].type.kind == collie::Kind::Vec2);
    CHECK(form.type.properties[4].type.parts.size() == 3);
    CHECK(form.type.properties[5].type.kind == collie::Kind::Color);
    CHECK(form.type.properties[5].label == "Rim Color");
    CHECK(form.type.properties[6].type.assetType == "Texture");

    // The colour picker follows what the file has, not only the name.
    collie::Object data = form.data;
    data.set("values.shift", "#FF0000");
    REQUIRE(changeMaterial(f.document, f.path, data).ok());
    CHECK(f.form().type.properties[4].type.kind == collie::Kind::Color);
}

TEST_CASE("changes to a material are written at once, and can be undone") {
    Materials f;
    const std::string before = f.read(f.path.c_str());
    collie::Object data = f.form().data;
    data.set("values.amount", 0.5);
    data.set("values.color", "#FF0000FF");
    data.set("blend", "add");

    REQUIRE(changeMaterial(f.document, f.path, data).ok());

    const auto material = f.engine.engine().assets().load<dalmatian::MaterialAsset>(f.path);
    CHECK(material->blend() == dalmatian::Blend::Add);
    const collie::Object written = f.form().data;
    for (const auto& [name, entry] : data) {
        CAPTURE(name);
        const collie::Value* found = written.find(name);
        REQUIRE(found);
        CHECK(*found == entry);
    }
    data.set("values.amount", "much");
    CHECK_FALSE(changeMaterial(f.document, f.path, data).ok());
    data.erase("shader");
    CHECK_FALSE(changeMaterial(f.document, f.path, data).ok());
    REQUIRE(f.document.undo().ok());
    CHECK(f.read(f.path.c_str()) == before);
}

TEST_CASE("another shader takes over the values that it has as well") {
    Materials f;
    f.write("other.hlsl", "#include \"mutt/sprite.hlsli\"\nfloat amount;\nfloat4 shade(Sprite s) { return amount; }\n");
    collie::Object data = f.form().data;
    data.set("values.amount", 0.5);
    data.set("values.color", "#FF0000FF");
    REQUIRE(changeMaterial(f.document, f.path, data).ok());
    collie::Object other;
    other.set("path", "res://other.hlsl");
    data.set("shader", std::move(other));

    REQUIRE(changeMaterial(f.document, f.path, data).ok());

    CHECK(f.form().data.find("values.amount"));
    CHECK_FALSE(f.form().data.find("values.color"));
}

TEST_CASE("a material whose shader has a mistake keeps its values") {
    Materials f;
    f.write("wrong.hlsl", "#include \"mutt/sprite.hlsli\"\nfloat amount;\nfloat4 shade(Sprite s) { return wrong; }\n");
    f.write("gold.material", R"({"format": "mutt.material", "version": 1, "shader": {"path": "res://wrong.hlsl"},
        "values": {"amount": 0.5}})");
    CHECK_FALSE(f.form().hasInputs);
    CHECK(f.names() == Names{"shader", "blend"});
    collie::Object data = f.form().data;
    data.set("blend", "add");

    REQUIRE(changeMaterial(f.document, f.path, data).ok());

    CHECK(f.form().data.find("values.amount"));
}

namespace {

struct Texts : HeadlessEditor {
    const std::vector<std::string> paths{"res://en.strings", "res://de.strings"};
    using Strings = std::map<std::string, std::string, std::less<>>;

    Texts()
        : HeadlessEditor({.files = {{"en.strings",
                                     R"({"format": "mutt.strings", "version": 1, "note": "kept",
                                         "strings": {"start": "Start", "quit": "Quit"}})"},
                                    {"de.strings",
                                     R"({"format": "mutt.strings", "version": 1, "strings": {"start": "Los"}})"}}}) {}
    Strings strings(int file) {
        return engine.engine().assets().load<papillon::StringTable>(paths[static_cast<std::size_t>(file)], "a test")->strings();
    }
};

}  // namespace

TEST_CASE("texts are changed in the file of their language, and take effect at once") {
    Texts t;
    REQUIRE(changeText(t.document, t.paths, t.paths[1], "quit", "Ende").ok());
    CHECK(t.strings(1) == Texts::Strings{{"quit", "Ende"}, {"start", "Los"}});
    CHECK(t.strings(0).size() == 2);
    REQUIRE(t.document.undo().ok());
    CHECK(t.strings(1) == Texts::Strings{{"start", "Los"}});
}

TEST_CASE("an empty text is left out, but the last one keeps its key") {
    Texts t;
    REQUIRE(changeText(t.document, t.paths, t.paths[0], "start", "").ok());
    CHECK(t.strings(0) == Texts::Strings{{"quit", "Quit"}});
    REQUIRE(changeText(t.document, t.paths, t.paths[1], "start", "").ok());
    CHECK(t.strings(1) == Texts::Strings{{"start", ""}});
}

TEST_CASE("a text is added, renamed, and removed in all languages with one undo step") {
    Texts t;
    REQUIRE(addText(t.document, t.paths, "help").ok());
    CHECK(t.strings(0).at("help").empty());
    CHECK_FALSE(addText(t.document, t.paths, "start").ok());
    CHECK_FALSE(addText(t.document, t.paths, "").ok());

    REQUIRE(renameText(t.document, t.paths, "start", "menu.start").ok());
    CHECK(t.strings(0).at("menu.start") == "Start");
    CHECK(t.strings(1).at("menu.start") == "Los");
    CHECK_FALSE(renameText(t.document, t.paths, "quit", "menu.start").ok());

    REQUIRE(removeText(t.document, t.paths, "menu.start").ok());
    CHECK(t.strings(1).empty());
    REQUIRE(t.document.undo().ok());
    REQUIRE(t.document.undo().ok());
    CHECK(t.strings(0).at("start") == "Start");
    CHECK(t.strings(1).at("start") == "Los");
    CHECK(t.engine.platform().files().readText(t.engine.projectFolder() + "/en.strings")->find("kept") !=
          std::string::npos);
}
