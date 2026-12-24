#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstring>
#include <fstream>
#include <iterator>

#include "image_compare.h"
#include "mutt/corgi/game_object.h"
#include "mutt/dalmatian/camera.h"
#include "mutt/dalmatian/material.h"
#include "mutt/dalmatian/particle_emitter.h"
#include "mutt/dalmatian/sprite_renderer.h"
#include "mutt/papillon/elements.h"
#include "mutt/papillon/ui_service.h"

using namespace mutt;
using namespace mutt::dalmatian;
using namespace mutt::terrier;

namespace {

// 32 x 16 pixels: an arrow that shows its direction, and a half transparent square on the right.
std::string testImage() {
    Image image{{32, 16}, std::vector<std::byte>(std::size_t{32} * 16 * 4)};
    const auto set = [&](int x, int y, Color color) {
        const std::uint32_t packed = color.toRgba8();
        std::memcpy(&image.pixels[static_cast<std::size_t>(y * 32 + x) * 4], &packed, 4);
    };
    for (int y = 0; y < 16; ++y) {
        for (int x = 0; x < 16; ++x) {
            const bool shaft = x < 9 && y >= 6 && y < 10;
            const bool head = x >= 8 && std::abs(2 * y - 15) <= 2 * (15 - x) + 1;
            if (shaft || head) {
                // The top half is lighter.
                set(x, y, y < 8 ? Color{1, 0.8f, 0.2f, 1} : Color{0.7f, 0.4f, 0.1f, 1});
            }
            set(x + 16, y, {0.2f, 0.6f, 1, 0.5f});
        }
    }
    const auto bytes = encodePng(image);
    REQUIRE(bytes.ok());
    return {reinterpret_cast<const char*>(bytes->data()), bytes->size()};
}

std::string checkScene(const std::string& name, const std::string& objects,
                       const std::string& layers = R"(["back", "default", "front"])") {
    basenji::setMainThread();
    const auto gpu = createOffscreenGpuDevice();
    REQUIRE(gpu.ok());
    HeadlessOptions options;
    options.gpu = gpu->get();
    options.files = {
        {"project.mutt", R"({"format": "mutt.project", "version": 1, "name": "Images", "sections": {
            "rendering": {"pixelsPerUnit": 16, "layers": )" + layers + "}}}"},
        {"image.tileset", R"({"format": "mutt.tileset", "version": 1, "texture": {"path": "res://image.png"},
                              "tileSize": [16, 16]})"},
        {"image.png", testImage()},
        {"image.png.meta", R"({"format": "mutt.meta", "version": 1, "id": "000000000000000000000000000000aa",
                               "importer": "texture"})"},
        {"test.scene", R"({"format": "mutt.scene", "version": 1, "objects": [
            {"id": "00000000000000ff", "name": "Camera", "components": [{"id": "00000000000000fe", "type": "Camera",
             "properties": {"height": 8, "background": "#303040FF"}}]},)" + objects + "]}"}};
    HeadlessEngine engine(std::move(options));
    engine.loadScene("res://test.scene");
    engine.run(1);
    CHECK(engine.log().errorCount() == 0);
    // 32 screen pixels for each world unit, so 2 for each image pixel.
    return compareWithReference(drawImage(engine, **gpu, {256, 256}), name);
}

std::string sprite(int id, const std::string& position, const std::string& properties, const std::string& more = {}) {
    const std::string number = std::to_string(id);
    const std::string objectId = std::string(16 - number.size(), '0') + number;
    const std::string componentId = "1" + std::string(15 - number.size(), '0') + number;
    return R"({"id": ")" + objectId + R"(", "name": "Sprite", "transform": {"position": )" + position + more +
           R"(}, "components": [{"id": ")" + componentId +
           R"(", "type": "SpriteRenderer", "properties": {"sprite": {"$asset": "000000000000000000000000000000aa",
              "path": "res://image.png"})" + properties + "}}]}";
}

// A 12 x 12 panel with corners of 4 pixels in other colours than its edges and its middle.
std::string panelImage() {
    Image image{{12, 12}, std::vector<std::byte>(std::size_t{12} * 12 * 4)};
    for (int y = 0; y < 12; ++y) {
        for (int x = 0; x < 12; ++x) {
            const bool sideX = x < 4 || x >= 8;
            const bool sideY = y < 4 || y >= 8;
            const bool cut = (x == 0 || x == 11) && (y == 0 || y == 11);  // transparent, to round the corners
            const Color color = cut              ? Color{0, 0, 0, 0}
                                : sideX && sideY ? Color{1, 0.8f, 0.2f, 1}
                                : sideX          ? Color{0.2f, 0.6f, 1, 1}
                                : sideY          ? Color{0.3f, 0.9f, 0.4f, 1}
                                                 : Color{0.85f, 0.85f, 0.9f, 1};
            const std::uint32_t packed = color.toRgba8();
            std::memcpy(&image.pixels[static_cast<std::size_t>(y * 12 + x) * 4], &packed, 4);
        }
    }
    const auto bytes = encodePng(image);
    REQUIRE(bytes.ok());
    return {reinterpret_cast<const char*>(bytes->data()), bytes->size()};
}

// A game with a UI that covers its reference size exactly.
struct UiScene {
    std::unique_ptr<GpuDevice> gpu;
    std::unique_ptr<HeadlessEngine> engine;
    papillon::Canvas* canvas = nullptr;
    PixelSize size;

    explicit UiScene(PixelSize pixels) : size(pixels) {
        basenji::setMainThread();
        auto device = createOffscreenGpuDevice();
        REQUIRE(device.ok());
        gpu = std::move(*device);
        std::ifstream font(MUTT_NOTO_SANS, std::ios::binary);
        REQUIRE(font);
        HeadlessOptions options;
        options.gpu = gpu.get();
        options.files = {
            {"project.mutt", R"({"format": "mutt.project", "version": 1, "name": "Images", "sections": {"rendering": {
                "defaultFont": {"path": "res://font.ttf"}}}})"},
            {"font.ttf", std::string(std::istreambuf_iterator<char>(font), {})},
            {"image.png", testImage()},
            {"panel.png", panelImage()},
            {"test.scene", R"({"format": "mutt.scene", "version": 1, "objects": [
                {"id": "00000000000000ff", "name": "Camera", "components": [{"id": "00000000000000fe", "type": "Camera",
                 "properties": {"background": "#303040FF"}}]}]})"}};
        engine = std::make_unique<HeadlessEngine>(std::move(options));
        engine->loadScene("res://test.scene");
        canvas = engine->world().scene().createObject("Canvas")->addComponent<papillon::Canvas>();
        canvas->setReferenceSize({static_cast<float>(size.width), static_cast<float>(size.height)});
    }
    // From the top left.
    corgi::GameObject& element(const Rect& place) {
        corgi::GameObject& object = *engine->world().scene().createObject("Element", &canvas->gameObject());
        auto& rect = *object.addComponent<papillon::UIRect>();
        rect.setHorizontal(papillon::HorizontalAnchor::Left);
        rect.setVertical(papillon::VerticalAnchor::Top);
        rect.setOffset(place.min());
        rect.setSize(place.size());
        return object;
    }
    papillon::UIImage& image(const Rect& place, const char* sprite) {
        auto& image = *element(place).addComponent<papillon::UIImage>();
        if (sprite) {
            image.setSprite(engine->world().assets().load<Texture>(sprite));
            REQUIRE(image.sprite());
        }
        return image;
    }
    Image draw() {
        Image picture = drawFrame(*engine, *gpu, size);
        CHECK(engine->log().errorCount() == 0);
        CHECK(engine->log().warningCount() == 0);
        return picture;
    }
};

const std::string arrow = R"(, "region": [0, 0, 16, 16])";
const std::string square = R"(, "region": [16, 0, 16, 16])";

}  // namespace

TEST_CASE("regions, tint, transparency, and flipping look right") {
    CHECK(checkScene("sprites", sprite(1, "[-2, 2]", "") + "," + sprite(2, "[1, 2]", arrow) + "," +
                                    sprite(3, "[2.5, 2]", arrow + R"(, "flipX": true)") + "," +
                                    sprite(4, "[-3, 0]", arrow + R"(, "flipY": true)") + "," +
                                    sprite(5, "[-1, 0]", arrow + R"(, "tint": "#40FF80FF")") + "," +
                                    sprite(6, "[1, 0]", arrow + R"(, "tint": "#FFFFFF60")") + "," +
                                    sprite(7, "[3, 0]", arrow + R"(, "pivot": [0, 0])") + "," +
                                    sprite(8, "[-1, -2]", arrow) + "," + sprite(9, "[-0.5, -2]", square)) == "");
}

TEST_CASE("layers and order decide what is on top") {
    CHECK(checkScene("layers",
                     sprite(1, "[-2, 0]", square + R"(, "layer": "front", "tint": "#FF0000FF")") + "," +
                         sprite(2, "[-1.5, 0]", arrow) + "," +
                         sprite(3, "[-1.75, 0.5]", square + R"(, "layer": "back", "tint": "#00FF00FF")") + "," +
                         sprite(4, "[1.5, 0]", arrow + R"(, "order": 1)") + "," + sprite(5, "[2, 0]", square) + "," +
                         sprite(6, "[1.75, 0.5]", arrow + R"(, "order": -1)")) == "");
}

TEST_CASE("in a view from above, characters are in front of and behind trees, rows of tiles, and figures") {
    // The arrows are characters. Three are in front of something, and three behind it.
    const std::string tree = square + R"(, "tint": "#40C040FF")";
    const std::string figure = R"({"id": "0000000000000050", "name": "Figure", "transform": {"position": [2, -1]},
        "components": [{"id": "0000000000000051", "type": "SortGroup"}]},)";
    const std::string part = R"("parent": "0000000000000050", )";
    std::string hat = sprite(5, "[0, 1]", tree + R"(, "order": 1)");
    std::string body = sprite(6, "[0, 0]", square + R"(, "tint": "#C04040FF")");
    hat.insert(1, part);
    body.insert(1, part);
    CHECK(checkScene("view_from_above",
                     sprite(1, "[-2.5, 2.25]", arrow) + "," + sprite(2, "[-2, 2]", tree) + "," +
                         sprite(3, "[1.5, 1.75]", arrow) + "," + sprite(4, "[2, 2]", tree) + "," + figure + hat + "," +
                         body + "," + sprite(7, "[1.75, -0.5]", arrow) + "," + sprite(8, "[2.5, -1.5]", arrow) + "," +
                         sprite(9, "[-2.5, -0.75]", arrow) + "," + sprite(10, "[-1.5, -3.25]", arrow) +
                         R"(, {"id": "0000000000000060", "name": "Hedges", "transform": {"position": [-4, -3]},
                          "components": [{"id": "0000000000000061", "type": "Tilemap", "properties": {
                              "tileset": {"path": "res://image.tileset"},
                              "cells": {"0,0": "3x1 29x-1 3x1 29x-1 3x1 957x-1"}}}]})",
                     R"([{"name": "default", "sort": "vertical"}])") == "");
}

TEST_CASE("mirrored and turned tiles look right") {
    // Mirrored ones are in the upper row. Both rows are turned further from left to right.
    CHECK(checkScene("turned_tiles", R"({"id": "0000000000000060", "name": "Map", "transform": {"position": [-2, -1]},
        "components": [{"id": "0000000000000061", "type": "Tilemap", "properties": {"tileset": {"path": "res://image.tileset"},
            "cells": {"0,0": "0 0r90 0r180 0r270 28x-1 0f 0fr90 0fr180 0fr270 988x-1"}}}]})") == "");
}

TEST_CASE("the level of the sample game looks right") {
    basenji::setMainThread();
    const auto gpu = createOffscreenGpuDevice();
    REQUIRE(gpu.ok());
    HeadlessOptions options;
    options.gpu = gpu->get();
    options.copyOf = std::string(MUTT_SAMPLES_FOLDER) + "/platformer";
    HeadlessEngine engine(std::move(options));
    engine.loadScene("res://scenes/level1.scene");
    engine.run(30);
    CHECK(engine.log().errorCount() == 0);
    CHECK(compareWithReference(drawImage(engine, **gpu, {640, 352}), "platformer") == "");
}

TEST_CASE("the menus and levels of Good Boy look right") {
    basenji::setMainThread();
    const auto gpu = createOffscreenGpuDevice();
    REQUIRE(gpu.ok());
    HeadlessOptions options;
    options.gpu = gpu->get();
    options.copyOf = std::string(MUTT_SAMPLES_FOLDER) + "/good_boy";
    HeadlessEngine engine(std::move(options));
    const auto check = [&](const char* name) {
        INFO(name);
        // The size that the menus are made for. At others, edges of buttons and of picture pixels can lie on the centres
        // of screen pixels, where each graphics card rounds in its own way.
        CHECK(compareWithReference(drawFrame(engine, **gpu, {1280, 720}), name) == "");
    };
    const auto press = [&](const char* input) {
        engine.press(input);
        engine.run(2);
        engine.release(input);
        engine.run(2);
    };
    engine.loadScene("res://scenes/menu.scene");
    engine.run(30);
    check("good_boy_menu");
    press("key:Down");
    press("key:Enter");
    engine.run(5);
    check("good_boy_options");
    engine.loadScene("res://scenes/level1.scene");
    engine.run(30);
    press("key:Escape");
    engine.run(5);
    check("good_boy_pause");
    engine.loadScene("res://scenes/level3.scene");
    engine.run(5);
    engine.find("Player")->transform().teleport({38.5f, 6.5f});
    engine.run(60);
    check("good_boy_level3");
    CHECK(engine.log().errorCount() == 0);
}

TEST_CASE("the farm, the house, and the forest of Night Watch look right") {
    basenji::setMainThread();
    const auto gpu = createOffscreenGpuDevice();
    REQUIRE(gpu.ok());
    HeadlessOptions options;
    options.gpu = gpu->get();
    options.copyOf = std::string(MUTT_SAMPLES_FOLDER) + "/night_watch";
    HeadlessEngine engine(std::move(options));
    // Lets the same particles fly for this many frames each time.
    const auto fly = [&](int frames) {
        std::int64_t seed = 0;
        for (const auto& scene : engine.world().scenes()) {
            for (const auto& root : scene->roots()) {
                corgi::forEachInTree(*root, [&seed](corgi::GameObject& object) {
                    if (auto* emitter = object.getComponent<ParticleEmitter>(); emitter && emitter->playOnStart()) {
                        emitter->setSeed(++seed);
                        emitter->clear();
                        emitter->play();
                    }
                });
            }
        }
        engine.run(frames);
    };
    const auto check = [&](const char* name) {
        INFO(name);
        CHECK(compareWithReference(drawFrame(engine, **gpu, {1280, 720}), name) == "");
    };
    const auto press = [&](const char* input) {
        engine.press(input);
        engine.run(2);
        engine.release(input);
        engine.run(2);
    };
    const auto place = [&](Vec2 position) {
        engine.find("Dog")->transform().teleport(position);
        engine.run(60);
    };
    engine.loadScene("res://scenes/menu.scene");
    fly(90);
    check("night_watch_menu");
    press("key:Enter");
    engine.run(5);
    fly(90);
    check("night_watch_farm");
    place(engine.find("House door")->transform().worldPosition());
    fly(60);
    place({111.5f, 4.4f});  // the farmer begins to talk, and the game waits
    check("night_watch_house");
    for (int i = 0; i < 3; ++i) {
        press("key:Enter");
    }
    place({110, 1.4f});
    place(engine.find("To the forest")->transform().worldPosition());
    place({21, 21});
    fly(60);
    check("night_watch_forest");
    engine.loadScene("res://scenes/ending.scene");
    fly(90);
    check("night_watch_ending");
    CHECK(engine.log().errorCount() == 0);
}

TEST_CASE("a rotated and scaled child follows its parent") {
    const std::string child = sprite(2, "[1.5, 0]", arrow, R"(, "rotation": 45, "scale": [0.5, 1])");
    CHECK(checkScene("hierarchy", sprite(1, "[-1, -1]", arrow, R"(, "rotation": 30, "scale": [2, 2])") + "," +
                                      child.substr(0, child.size() - 1) + R"(, "parent": "0000000000000001"})") == "");
}

TEST_CASE("text in several alphabets, sizes, and alignments looks right") {
    basenji::setMainThread();
    const auto read = [](const char* path) {
        std::ifstream file(path, std::ios::binary);
        REQUIRE(file);
        return std::string(std::istreambuf_iterator<char>(file), {});
    };
    const auto text = [](int id, const std::string& position, const std::string& properties) {
        const std::string number = "000000000000000" + std::to_string(id);
        return R"({"id": ")" + number + R"(", "name": "Text", "transform": {"position": )" + position +
               R"(}, "components": [{"id": "1)" + number.substr(1) + R"(", "type": "TextRenderer", "properties": )" +
               properties + "}]}";
    };
    const auto gpu = createOffscreenGpuDevice();
    REQUIRE(gpu.ok());
    HeadlessOptions options;
    options.gpu = gpu->get();
    options.files = {
        {"project.mutt", R"({"format": "mutt.project", "version": 1, "name": "Images", "sections": {"rendering": {
            "defaultFont": {"path": "res://latin.ttf"}, "fallbackFonts": [{"path": "res://japanese.otf"}]}}})"},
        {"latin.ttf", read(MUTT_NOTO_SANS)},
        {"japanese.otf", read(MUTT_NOTO_SANS_JP)},
        {"test.scene", R"({"format": "mutt.scene", "version": 1, "objects": [
            {"id": "00000000000000ff", "name": "Camera", "components": [{"id": "00000000000000fe", "type": "Camera",
             "properties": {"height": 8, "background": "#303040FF"}}]},)" +
            text(1, "[0, 3]", R"({"text": "Mutt \u041c\u0430\u0442\u0442 \u72ac"})") + "," +
            text(2, "[-3.8, 1]", R"({"text": "Left and\nwrapped to a narrow width", "size": 0.6, "align": "left",
                 "wrapWidth": 3.5, "pivot": [0, 0.5], "color": "#FFD040FF"})") + "," +
            text(3, "[3.8, 1]", R"({"text": "Right and\nwrapped to a narrow width", "size": 0.6, "align": "right",
                 "wrapWidth": 3.5, "pivot": [1, 0.5], "color": "#40D0FFFF"})") + "," +
            text(4, "[0, -1.7]", R"({"text": "small text stays readable", "size": 0.4})") + "," +
            text(5, "[0, -3]", R"({"text": "\u65e5\u672c\u8a9e", "size": 1.8, "color": "#FFFFFF80"})") + "]}"}};
    HeadlessEngine engine(std::move(options));
    engine.loadScene("res://test.scene");
    engine.run(1);
    CHECK(engine.log().errorCount() == 0);
    CHECK(engine.log().warningCount() == 0);
    CHECK(compareWithReference(drawImage(engine, **gpu, {512, 512}), "text") == "");
}

TEST_CASE("images in the UI keep their borders, and are filled from every side") {
    using papillon::FillDirection;
    UiScene ui({320, 200});
    ui.image({10, 10, 100, 60}, "res://panel.png").setBorder({4, 4, 4, 4});
    ui.image({120, 10, 100, 60}, "res://panel.png");
    ui.image({230, 10, 6, 60}, "res://panel.png").setBorder({4, 4, 4, 4});  // too narrow for both borders
    ui.image({250, 10, 60, 60}, "res://image.png").setKeepAspect(true);
    float x = 10;
    for (const FillDirection direction :
         {FillDirection::Right, FillDirection::Left, FillDirection::Up, FillDirection::Down}) {
        auto& framed = ui.image({x, 80, 65, 40}, "res://panel.png");
        framed.setBorder({4, 4, 4, 4});
        framed.setFill(0.7f);
        framed.setFillDirection(direction);
        auto& plain = ui.image({x, 130, 65, 20}, nullptr);
        plain.setTint({1, 0.3f, 0.3f, 1});
        plain.setFill(0.3f);
        plain.setFillDirection(direction);
        x += 75;
    }
    auto& turned = ui.image({30, 165, 60, 20}, "res://panel.png");
    turned.setBorder({4, 4, 4, 4});
    turned.setTint({1, 1, 1, 0.5f});
    turned.gameObject().transform().setRotation(15);
    turned.gameObject().transform().setScale({1.5f, 1});
    CHECK(compareWithReference(ui.draw(), "ui_images") == "");
}

TEST_CASE("text in the UI is aligned, wrapped, and made smaller to fit") {
    using papillon::VerticalAlign;
    UiScene ui({360, 220});
    const auto text = [&](const Rect& place, const char* content) -> papillon::UIText& {
        auto& object = ui.element(place);
        object.addComponent<papillon::UIImage>()->setTint({0, 0, 0, 0.5f});
        auto& component = *object.addComponent<papillon::UIText>();
        component.setText(content);
        component.setSize(16);
        return component;
    };
    float y = 10;
    for (const VerticalAlign vertical : {VerticalAlign::Top, VerticalAlign::Middle, VerticalAlign::Bottom}) {
        float x = 10;
        for (const TextAlign align : {TextAlign::Left, TextAlign::Center, TextAlign::Right}) {
            auto& component = text({x, y, 80, 40}, "Start");
            component.setAlign(align);
            component.setVerticalAlign(vertical);
            component.setWrap(false);
            x += 90;
        }
        y += 50;
    }
    text({280, 10, 70, 140}, "Lines are broken at the width of the element").setColor({1, 0.8f, 0.2f, 1});
    text({10, 165, 160, 45}, "This text would be too large, so it is made smaller until all of it fits")
        .setOverflow(papillon::TextOverflow::Shrink);
    auto& shown = text({200, 180, 130, 16}, "This one leaves its box");
    shown.setWrap(false);
    shown.setSize(20);
    CHECK(compareWithReference(ui.draw(), "ui_text") == "");
}

TEST_CASE("buttons show their state") {
    constexpr PixelSize part{100, 150};
    UiScene ui(part);
    ui.canvas->setModal(true);
    // A coloured image, a white rectangle, and one with an image of its own for each state. Without their borders of 4
    // pixels, they are whole multiples of the images, so that no pixel is exactly between two texels, where GPUs differ.
    std::array<papillon::UIButton*, 3> buttons{};
    for (int i = 0; i < 3; ++i) {
        auto& image = ui.image({10, 10 + 45 * static_cast<float>(i), 80, 40}, i == 1 ? nullptr : "res://panel.png");
        image.setBorder({4, 4, 4, 4});
        buttons[static_cast<std::size_t>(i)] = image.gameObject().addComponent<papillon::UIButton>();
    }
    using State = papillon::UIButton::State;
    auto& own = *buttons[2];
    const auto other = ui.engine->world().assets().load<Texture>("res://image.png");
    own.setSprite<State::Hover>(other);
    own.setTint<State::Hover>({1, 0, 0, 0.5f});
    own.setSprite<State::Pressed>(other);
    own.setSprite<State::Disabled>(other);
    own.setSprite<State::Focus>(other);
    own.setTint<State::Focus>({0, 0, 0, 0});

    // From left to right: normal, focus, hover, pressed, disabled. Only one button can be in focus at a time.
    Image all{{part.width * 5, part.height}, {}};
    all.pixels.resize(static_cast<std::size_t>(all.size.width * all.size.height) * 4);
    const auto copy = [&](const Image& picture, int column, int top, int height) {
        for (int y = top; y < top + height; ++y) {
            const std::size_t line = static_cast<std::size_t>(part.width) * 4;
            std::memcpy(&all.pixels[(static_cast<std::size_t>(y) * 5 + static_cast<std::size_t>(column)) * line],
                        &picture.pixels[static_cast<std::size_t>(y) * line], line);
        }
    };
    ui.draw();
    copy(ui.draw(), 0, 0, part.height);
    auto& service = *ui.engine->world().service<papillon::UiService>();
    auto& platform = ui.engine->platform();
    for (int i = 0; i < 3; ++i) {
        const int top = i == 0 ? 0 : 5 + 45 * i;
        const int height = (i == 2 ? part.height : 5 + 45 * (i + 1)) - top;
        REQUIRE(service.focus(buttons[static_cast<std::size_t>(i)]->gameObject().handle()).ok());
        ui.draw();
        copy(ui.draw(), 1, top, height);
        platform.push(newfoundland::MouseMoveEvent{.position = {50, 27 + 45 * static_cast<float>(i)}});
        copy(ui.draw(), 2, top, height);
        platform.push(newfoundland::MouseButtonEvent{newfoundland::MouseButton::Left, true});
        copy(ui.draw(), 3, top, height);
        platform.push(newfoundland::MouseButtonEvent{newfoundland::MouseButton::Left, false});
        ui.draw();
    }
    for (papillon::UIButton* button : buttons) {
        button->setInteractable(false);
    }
    copy(ui.draw(), 4, 0, part.height);
    CHECK(compareWithReference(all, "ui_buttons") == "");
}

TEST_CASE("materials and full-screen effects look right, and leave the UI alone") {
    UiScene ui({320, 200});
    const auto write = [&](const std::string& name, const std::string& text) {
        const std::string path = ui.engine->projectFolder() + "/" + name;
        REQUIRE(ui.engine->platform().files().writeAtomic(path, std::string_view(text)).ok());
    };
    write("outline.hlsl", R"(#include "mutt/sprite.hlsli"
float4 color;
float4 shade(Sprite sprite) {
    // The colour appears where the image is transparent, but a neighbour is not.
    const float4 own = sampleSprite(sprite.uv);
    const float around = max(max(sampleSprite(sprite.uv + float2(sprite.texel.x, 0)).a,
                                 sampleSprite(sprite.uv - float2(sprite.texel.x, 0)).a),
                             max(sampleSprite(sprite.uv + float2(0, sprite.texel.y)).a,
                                 sampleSprite(sprite.uv - float2(0, sprite.texel.y)).a));
    return own + color * (1 - own.a) * around;
}
)");
    write("outline.material", R"({"format": "mutt.material", "version": 1, "shader": {"path": "res://outline.hlsl"},
        "values": {"color": "#FF40FF"}})");
    write("shift.hlsl", R"(#include "mutt/screen.hlsli"
float pixels;
float4 shade(float2 uv) {
    // Every second band of 20 pixels is moved to the side, and grey.
    const bool odd = fmod(floor(uv.y * screenSize.y / 20), 2) == 1;
    const float4 color = sampleScreen(uv + float2(odd ? pixels / screenSize.x : 0, 0));
    return odd ? float4(color.ggg, color.a) : color;
}
)");
    write("shift.material", R"({"format": "mutt.material", "version": 1, "shader": {"path": "res://shift.hlsl"},
        "values": {"pixels": 10}})");
    labrador::AssetManager& assets = ui.engine->world().assets();
    assets.refresh();
    const auto outline = assets.load<MaterialAsset>("res://outline.material");
    // 20 pixels for each unit, so 64 for the arrow and its square, and 2 for each pixel of the image.
    for (int i = 0; i < 3; ++i) {
        auto& object = *ui.engine->world().scene().createObject("Sprite");
        object.transform().setPosition({static_cast<float>(i) * 5 - 5, 1});
        object.transform().setScale({3.2f, 3.2f});
        auto& sprite = *object.addComponent<SpriteRenderer>();
        sprite.setSprite(assets.load<Texture>("res://image.png"));
        if (i > 0) {
            sprite.setMaterial(outline);
        }
        if (i == 2) {
            REQUIRE(sprite.setValue("color", Color{0.2f, 1, 0.2f, 1}).ok());
        }
    }
    ui.engine->world().each<Camera>([&](Camera& camera) {
        camera.setHeight(10);
        camera.setEffects({assets.load<MaterialAsset>("res://shift.material")});
    });
    auto& image = ui.image({10, 140, 64, 32}, "res://image.png");
    image.setMaterial(outline);
    ui.image({90, 140, 64, 32}, "res://image.png");
    CHECK(compareWithReference(ui.draw(), "materials") == "");
}

TEST_CASE("three coloured lights over ambient light look right") {
    const auto light = [](int id, const std::string& position, const std::string& properties) {
        const std::string number = std::to_string(id);
        return R"(,{"id": "00000000000001)" + number + R"(", "name": "Light", "transform": {"position": )" + position +
               R"(}, "components": [{"id": "00000000000002)" + number + R"(", "type": "PointLight", "properties": {)" +
               properties + "}}]}";
    };
    CHECK(checkScene("lights",
                     sprite(1, "[0, 0]", R"(, "region": [16, 0, 1, 1], "layer": "back", "tint": "#FFFFFFFF")",
                            R"(, "scale": [160, 160])") + "," +
                         sprite(2, "[-2, 0]", R"(, "region": [0, 0, 16, 16])") + "," +
                         sprite(3, "[0, 0]", R"(, "region": [0, 0, 16, 16])") + "," +
                         sprite(4, "[2, 0]", R"(, "region": [0, 0, 16, 16], "layer": "front")") +
                         R"(,{"id": "0000000000000300", "name": "Night", "components": [{"id": "0000000000000301",
                             "type": "AmbientLight", "properties": {"color": "#8090FF", "intensity": 0.4}}]})" +
                         light(11, "[-2, 1]", R"("color": "#FF6040", "radius": 2.5, "intensity": 1.5)") +
                         light(12, "[1, 2]", R"("color": "#40FF60", "radius": 2, "falloff": 3)") +
                         light(13, "[1, -2]", R"("color": "#FFFFFF", "radius": 3, "layers": ["default"])"),
                     R"(["back", "default", {"name": "front", "lit": false}])") == "");
}

TEST_CASE("text fields look right while they are empty, filled in, and composed") {
    UiScene ui({320, 200});
    corgi::GameObject* last = nullptr;
    const auto field = [&](const Rect& place, dalmatian::TextAlign align) -> papillon::UITextField& {
        corgi::GameObject& object = ui.image(place, "res://panel.png").gameObject();
        object.getComponent<papillon::UIImage>()->setBorder({4, 4, 4, 4});
        auto& text = *object.addComponent<papillon::UIText>();
        text.setSize(20);
        text.setColor({0.1f, 0.1f, 0.2f, 1});
        text.setAlign(align);
        last = &object;
        auto& result = *object.addComponent<papillon::UITextField>();
        result.setCaretColor(Color::black());
        return result;
    };
    field({10, 10, 140, 32}, dalmatian::TextAlign::Left).setPlaceholder("Name");
    field({170, 10, 140, 32}, dalmatian::TextAlign::Right).setText("Rex");
    field({10, 56, 140, 32}, dalmatian::TextAlign::Left).setText("Much too long for this field");
    auto& secret = field({170, 56, 140, 32}, dalmatian::TextAlign::Center);
    secret.setPassword(true);
    secret.setText("secret");
    auto& disabled = field({10, 102, 140, 32}, dalmatian::TextAlign::Left);
    disabled.setText("Disabled");
    disabled.setInteractable(false);
    field({10, 150, 300, 32}, dalmatian::TextAlign::Left).setText("The good dog");
    ui.engine->run(2);
    auto& service = *ui.engine->world().service<papillon::UiService>();
    REQUIRE(service.focus(last->handle()).ok());
    ui.engine->run(1);
    ui.engine->press("key:Enter");
    ui.engine->run(1);
    ui.engine->release("key:Enter");
    ui.engine->run(1);
    SECTION("a word is selected") {
        ui.engine->press("key:LeftShift");
        ui.engine->press("key:LeftCtrl");
        ui.engine->press("key:Left");
        ui.engine->run(1);
        CHECK(compareWithReference(ui.draw(), "text-field-selection") == "");
    }
    SECTION("a word is composed") {
        ui.engine->platform().push(newfoundland::TextCompositionEvent{" is here", 4, 4});
        ui.engine->run(1);
        CHECK(compareWithReference(ui.draw(), "text-field-composition") == "");
    }
}
