#include <catch2/catch_test_macros.hpp>
#include <cstring>
#include <fstream>
#include <iterator>

#include "image_compare.h"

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

std::string checkScene(const std::string& name, const std::string& objects) {
    basenji::setMainThread();
    const auto gpu = createOffscreenGpuDevice();
    REQUIRE(gpu.ok());
    HeadlessOptions options;
    options.gpu = gpu->get();
    options.files = {
        {"project.mutt", R"({"format": "mutt.project", "version": 1, "name": "Images", "sections": {
            "rendering": {"pixelsPerUnit": 16, "layers": ["back", "default", "front"]}}})"},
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
