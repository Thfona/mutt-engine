#include <format>

#include "mutt/dalmatian/material.h"
#include "mutt/dalmatian/text_renderer.h"
#include "rendering_fixture.h"

using namespace mutt;
using namespace mutt::dalmatian;
using namespace mutt::dalmatian::test;

namespace {

struct Pixel {
    int r, g, b, a;
};

struct Scene : Rendering<GpuDevice> {
    static std::unique_ptr<GpuDevice> open() {
        basenji::setMainThread();
        auto device = createOffscreenGpuDevice();
        INFO((device ? std::string() : device.error().text()));
        REQUIRE(device.ok());
        return std::move(device).value();
    }
    explicit Scene(const std::string& settings = "{}") : Rendering(open(), settings) {}

    // What the player sees in a window of this size.
    std::vector<std::byte> drawWindow(PixelSize size) {
        const auto texture = gpu->createTexture({.size = size, .target = true});
        REQUIRE(texture.ok());
        service().setTarget(RenderTarget{*texture, size});
        REQUIRE(gpu->beginFrame().ok());
        frame();
        REQUIRE(gpu->endFrame().ok());
        auto pixels = gpu->readTexture(*texture);
        REQUIRE(pixels.ok());
        gpu->destroyTexture(*texture);
        service().setTarget(std::nullopt);
        width = size.width;
        CHECK(log->count(beagle::Severity::Error) == 0);
        return std::move(pixels).value();
    }

    // One world unit is one image pixel.
    static constexpr float ppu = 32.0f;
    std::vector<std::byte> draw(PixelSize size, TextureFormat format = TextureFormat::Rgba8,
                                Color background = Color::black()) {
        // New components take part from the next Start phase on.
        world->runPhase(Phase::Start, {});
        world->runPhase(Phase::Structure, {});
        const auto texture = gpu->createTexture({.size = size, .format = format, .target = true});
        REQUIRE(texture.ok());
        const View view{{0, 0}, static_cast<float>(size.height) / ppu, 0};
        REQUIRE(gpu->beginFrame().ok());
        const auto drawn = service().draw(view, {*texture, size, format}, background, 1.0f);
        INFO((drawn ? std::string() : drawn.error().text()));
        REQUIRE(drawn.ok());
        REQUIRE(gpu->endFrame().ok());
        auto pixels = gpu->readTexture(*texture);
        REQUIRE(pixels.ok());
        gpu->destroyTexture(*texture);
        width = size.width;
        return std::move(pixels).value();
    }
    Pixel at(const std::vector<std::byte>& pixels, int x, int y) const {
        const auto* p = &pixels[static_cast<std::size_t>(y * width + x) * 4];
        return {std::to_integer<int>(p[0]), std::to_integer<int>(p[1]), std::to_integer<int>(p[2]),
                std::to_integer<int>(p[3])};
    }
    int width = 0;
};

bool same(Pixel a, Pixel b, int tolerance = 1) {
    return std::abs(a.r - b.r) <= tolerance && std::abs(a.g - b.g) <= tolerance && std::abs(a.b - b.b) <= tolerance &&
           std::abs(a.a - b.a) <= tolerance;
}

}  // namespace

TEST_CASE("white at half alpha over black gives a grey of 128") {
    Scene scene;
    const auto image = scene.texture("white.png", solid(16, 16, Color{1, 1, 1, 0.5f}));
    scene.sprite(image, {0, 0});
    const auto tinted = scene.texture("solid.png", solid(16, 16, Color::white()));
    scene.sprite(tinted, {0.5f, 0}).setTint({1, 1, 1, 0.5f});

    const auto pixels = scene.draw({64, 64});
    CHECK(same(scene.at(pixels, 32, 32), {128, 128, 128, 255}));
    CHECK(same(scene.at(pixels, 48, 32), {128, 128, 128, 255}));
    CHECK(same(scene.at(pixels, 2, 2), {0, 0, 0, 255}));
}

TEST_CASE("an image is drawn upright, and flips mirror it") {
    Scene scene;
    Image image = solid(2, 2, Color::white());
    setPixel(image, 0, 0, {1, 0, 0, 1});  // top left
    setPixel(image, 1, 0, {0, 1, 0, 1});  // top right
    setPixel(image, 0, 1, {0, 0, 1, 1});  // bottom left
    const auto texture = scene.texture("corners.png", image);
    SpriteRenderer& sprite = scene.sprite(texture, {0, 0});

    auto pixels = scene.draw({2, 2});
    CHECK(same(scene.at(pixels, 0, 0), {255, 0, 0, 255}));
    CHECK(same(scene.at(pixels, 1, 0), {0, 255, 0, 255}));
    CHECK(same(scene.at(pixels, 0, 1), {0, 0, 255, 255}));
    sprite.setFlipX(true);
    pixels = scene.draw({2, 2});
    CHECK(same(scene.at(pixels, 0, 0), {0, 255, 0, 255}));
    sprite.setFlipY(true);
    pixels = scene.draw({2, 2});
    CHECK(same(scene.at(pixels, 0, 1), {0, 255, 0, 255}));
    // Counterclockwise, so the top right corner moves to the top left.
    sprite.setFlipX(false);
    sprite.setFlipY(false);
    sprite.transform().setRotation(90);
    pixels = scene.draw({2, 2});
    CHECK(same(scene.at(pixels, 0, 0), {0, 255, 0, 255}));
}

TEST_CASE("a region never shows its neighbours, at any scale and position") {
    Scene scene;
    Image image = solid(48, 16, Color{1, 0, 0, 1});
    for (int y = 0; y < 16; ++y) {
        for (int x = 16; x < 32; ++x) {
            setPixel(image, x, y, {0, 1, 0, 1});
        }
    }
    const bool linear = GENERATE(false, true);
    const auto texture =
        scene.texture("strip.png", image, linear ? R"({"format": "mutt.meta", "version": 1,
            "id": "00000000000000000000000000000001", "importer": "texture", "settings": {"filter": "linear"}})" : "");
    SpriteRenderer& sprite = scene.sprite(texture, {0.013f, 0.007f});
    sprite.setRegion(Rect{16, 0, 16, 16});
    sprite.transform().setScale({2.37f, 2.91f});
    sprite.transform().setRotation(13);
    const auto pixels = scene.draw({64, 64});
    bool red = false;
    for (std::size_t i = 0; i < pixels.size(); i += 4) {
        red = red || pixels[i] != std::byte{0};
    }
    CHECK_FALSE(red);
    CHECK(same(scene.at(pixels, 32, 32), {0, 255, 0, 255}));
}

TEST_CASE("images look the same whether they share a texture or not") {
    const std::string filter = GENERATE("nearest", "linear");
    CAPTURE(filter);
    const auto picture = [&](const std::string& pack) {
        Scene scene;
        for (int i = 0; i < 24; ++i) {
            // Transparent on one side, so that a neighbour would show.
            Image image = solid(9 + i % 7, 20 - i % 5, Color{static_cast<float>(i) / 24.0f, 0.5f, 1, 1});
            for (int y = 0; y < image.size.height; ++y) {
                setPixel(image, 0, y, {1, 1, 0, 0.25f});
                setPixel(image, y % image.size.width, y, {0, 0, 0, 0});
            }
            char id[33];
            std::snprintf(id, sizeof(id), "%032x", i + 1);
            const auto texture = scene.texture(
                "image" + std::to_string(i) + ".png", image,
                R"({"format": "mutt.meta", "version": 1, "id": ")" + std::string(id) +
                    R"(", "importer": "texture", "settings": {"filter": ")" + filter + R"(", "pack": )" + pack + "}}");
            // At odd places and angles, because a pixel exactly between two of the image can show either of them.
            SpriteRenderer& sprite = scene.sprite(
                texture, {static_cast<float>(i % 6) * 0.6137f - 1.5071f, static_cast<float>(i / 6) * 0.7319f - 1.1093f});
            sprite.transform().setRotation(static_cast<float>(i) * 15.37f + 3.1f);
            sprite.transform().setScale({1.0f + static_cast<float>(i) * 0.1f, 2.2f - static_cast<float>(i) * 0.05f});
            sprite.setFlipX(i % 2 == 0);
        }
        return scene.draw({160, 120});
    };
    const auto shared = picture("true");
    const auto alone = picture("false");
    int different = 0;
    for (std::size_t i = 0; i < shared.size(); ++i) {
        different += std::abs(std::to_integer<int>(shared[i]) - std::to_integer<int>(alone[i])) > 2 ? 1 : 0;
    }
    // The same limit as for reference images: 0.1% of the pixels.
    CHECK(different <= 160 * 120 * 4 / 1000);
}

TEST_CASE("the same scene is correct in targets with different sizes and pixel formats") {
    Scene scene;
    const auto image = scene.texture("orange.png", solid(32, 32, Color{1, 0.5f, 0, 1}));
    scene.sprite(image, {0, 0});
    auto pixels = scene.draw({128, 64}, TextureFormat::Rgba8);
    CHECK(same(scene.at(pixels, 64, 32), {255, 128, 0, 255}));
    CHECK(same(scene.at(pixels, 40, 32), {0, 0, 0, 255}));
    pixels = scene.draw({40, 80}, TextureFormat::Bgra8);
    CHECK(same(scene.at(pixels, 20, 40), {0, 128, 255, 255}));
    pixels = scene.draw({64, 64}, TextureFormat::Rgba16Float);
    std::uint16_t half[4];
    std::memcpy(half, &pixels[(32 * 64 + 32) * 8], sizeof(half));
    CHECK(half[0] == 0x3C00);  // 1.0
    CHECK(half[2] == 0x0000);
    CHECK(half[3] == 0x3C00);
}

TEST_CASE("debug lines appear on a real device") {
    Scene scene;
    scene.world->debugDraw().setEnabled("test", true);
    scene.world->debugDraw().line("test", {-1, 0.01f}, {1, 0.01f}, Color{0, 1, 0, 1});
    const auto pixels = scene.draw({64, 64});
    int green = 0;
    for (std::size_t i = 0; i < pixels.size(); i += 4) {
        green += pixels[i + 1] == std::byte{255} ? 1 : 0;
    }
    CHECK((green >= 60) == static_cast<bool>(MUTT_DEV));
}

TEST_CASE("letterbox fills the bars and the background with their colours") {
    Scene scene(R"({"resolution": {"size": [20, 10], "mode": "letterbox", "barColor": "#FF0000FF"}})");
    const auto image = scene.texture("white.png", solid(16, 16, Color::white()));
    // Reaches beyond the view on both sides.
    scene.sprite(image, {0, 0}).transform().setScale({100, 0.4f});
    Camera& camera = scene.camera();
    camera.setHeight(1);
    camera.setBackground({0, 0, 1, 1});
    const auto pixels = scene.drawWindow({60, 20});  // the area is 40 wide
    CHECK(same(scene.at(pixels, 9, 10), {255, 0, 0, 255}));
    CHECK(same(scene.at(pixels, 10, 10), {255, 255, 255, 255}));
    CHECK(same(scene.at(pixels, 49, 10), {255, 255, 255, 255}));
    CHECK(same(scene.at(pixels, 50, 10), {255, 0, 0, 255}));
    CHECK(same(scene.at(pixels, 10, 0), {0, 0, 255, 255}));
    CHECK(same(scene.at(pixels, 0, 0), {255, 0, 0, 255}));
}

TEST_CASE("in integer mode, every pixel of an image covers the same number of screen pixels") {
    Scene scene(R"({"pixelsPerUnit": 16, "resolution": {"size": [32, 18], "mode": "integer", "barColor": "#FF0000FF"}})");
    Image board = solid(16, 16, Color::white());
    for (int y = 0; y < 16; ++y) {
        for (int x = y % 2; x < 16; x += 2) {
            setPixel(board, x, y, Color::black());
        }
    }
    const auto image = scene.texture("board.png", board);
    for (const float x : {-1.0f, 0.0f, 1.0f}) {
        for (const float y : {-1.0f, 0.0f, 1.0f}) {
            scene.sprite(image, {x, y});
        }
    }
    const float offset = GENERATE(0.0f, 0.013f, -0.02f, 0.031f);
    scene.camera({offset, offset});
    const PixelSize window = GENERATE(PixelSize{96, 54}, PixelSize{96, 60}, PixelSize{128, 54}, PixelSize{101, 63});
    const auto pixels = scene.drawWindow(window);
    const int left = (window.width - 96) / 2;
    const int top = (window.height - 54) / 2;
    const Pixel first = scene.at(pixels, left, top);
    INFO("offset " << offset << ", window " << window.width << " x " << window.height);
    int wrong = 0;
    for (int y = 0; y < 54; ++y) {
        for (int x = 0; x < 96; ++x) {
            const bool isFirst = (x / 3 + y / 3) % 2 == 0;
            const int expected = isFirst ? first.r : 255 - first.r;
            const Pixel actual = scene.at(pixels, left + x, top + y);
            if (!same(actual, {expected, expected, expected, 255}) && wrong++ == 0) {
                std::string row;
                for (int i = 0; i < 96; ++i) {
                    const Pixel p = scene.at(pixels, left + i, top + y);
                    row += std::format(" {:02x}{:02x}{:02x}{:02x}", p.r, p.g, p.b, p.a);
                }
                UNSCOPED_INFO("the first wrong pixel is at " << x << ", " << y << ", in" << row);
            }
        }
    }
    CHECK(wrong == 0);
    if (left > 0) {
        CHECK(same(scene.at(pixels, left - 1, top), {255, 0, 0, 255}));
    }
}

// --- Text ---

TEST_CASE("text is sharp and on the right side at several sizes") {
    const PixelSize size{320, 160};
    for (const float height : {0.5f, 1.0f, 2.0f}) {
        CAPTURE(height);
        // Columns that contain something, for the first line and the second.
        std::vector<std::pair<int, int>> ends;
        for (const TextAlign align : {TextAlign::Left, TextAlign::Right}) {
            Scene scene;
            auto* text = scene.object("Text").addComponent<TextRenderer>();
            text->setText("I\nHHH");
            text->setSize(height);
            text->setAlign(align);
            const auto pixels = scene.draw(size);
            int solid = 0;
            for (const bool isUpper : {true, false}) {
                std::pair<int, int> end{size.width, -1};
                for (int y = isUpper ? 0 : size.height / 2; y < (isUpper ? size.height / 2 : size.height); ++y) {
                    for (int x = 0; x < size.width; ++x) {
                        const Pixel pixel = scene.at(pixels, x, y);
                        solid += pixel.r > 250;
                        if (pixel.r > 128) {
                            end = {std::min(end.first, x), std::max(end.second, x)};
                        }
                    }
                }
                ends.push_back(end);
            }
            // Strokes are not blurred away, even in the smallest size.
            CHECK(solid > 0);
        }
        const auto tolerance = static_cast<int>(height * 4.0f) + 2;
        CHECK(std::abs(ends[0].first - ends[1].first) <= tolerance);
        CHECK(std::abs(ends[2].second - ends[3].second) <= tolerance);
        CHECK(ends[2].first > ends[0].first + tolerance);
        // Centred as a whole.
        CHECK(std::abs(ends[1].first + ends[1].second - size.width) <= tolerance);
    }
}

TEST_CASE("text takes its colour, and is seen through where it is transparent") {
    Scene scene;
    auto* text = scene.object("Text").addComponent<TextRenderer>();
    text->setText("HHHH");
    text->setSize(4);
    text->setColor({1, 0, 0, 0.5f});
    const auto pixels = scene.draw({320, 160}, TextureFormat::Rgba8, {0, 0, 1, 1});
    int inside = 0;
    int outside = 0;
    for (int y = 0; y < 160; ++y) {
        for (int x = 0; x < 320; ++x) {
            inside += same(scene.at(pixels, x, y), {128, 0, 127, 255}, 2);
            outside += same(scene.at(pixels, x, y), {0, 0, 255, 255});
        }
    }
    CHECK(inside > 500);
    CHECK(outside > 5000);
}

namespace {

struct ShaderScene : Scene {
    using Scene::Scene;
    labrador::AssetRef<MaterialAsset> material(const std::string& name, const std::string& shader,
                                               const std::string& rest) {
        const auto write = [&](const std::string& file, const std::string& text) {
            REQUIRE(files.writeAtomic((root / file).generic_string(), std::string_view(text)).ok());
        };
        write(name + ".hlsl", shader);
        write(name + ".material", R"({"format": "mutt.material", "version": 1, "shader": {"path": "res://)" + name +
                                      ".hlsl\"}" + rest + "}");
        REQUIRE(assets->openIndex(labrador::IndexSource::Scan).ok());
        auto loaded = assets->load<MaterialAsset>("res://" + name + ".material");
        CHECK(log->count(beagle::Severity::Error) == 0);
        REQUIRE(loaded);
        REQUIRE(loaded->shader());
        return loaded;
    }
};

}  // namespace

TEST_CASE("a material changes one sprite and leaves its neighbour") {
    ShaderScene scene;
    const auto image = scene.texture("green.png", solid(16, 16, {0, 1, 0, 1}));
    Image halves = solid(2, 1, {1, 1, 1, 1});
    setPixel(halves, 1, 0, {0, 0, 0, 1});
    scene.texture("halves.png", halves);
    const auto material = scene.material("mix", R"(#include "mutt/sprite.hlsli"
float amount;
float4 color;
float3 more;
Texture2D halves;
float4 shade(Sprite sprite) {
    const float4 own = sampleSprite(sprite.uv) * sprite.tint;
    return lerp(own, float4(color.rgb + more, color.a), amount * sampleTexture(halves, sprite.localUv).r);
}
)", R"(, "values": {"amount": 1, "color": "#FF0000", "more": [0, 0, 0.2]},
        "textures": {"halves": {"path": "res://halves.png"}})");
    SpriteRenderer& changed = scene.sprite(image, {-0.25f, 0});
    changed.setMaterial(material);
    scene.sprite(image, {0.25f, 0});

    auto pixels = scene.draw({32, 16});
    CHECK(same(scene.at(pixels, 4, 8), {255, 0, 51, 255}));   // where the other texture is white
    CHECK(same(scene.at(pixels, 12, 8), {0, 255, 0, 255}));   // and where it is black
    CHECK(same(scene.at(pixels, 20, 8), {0, 255, 0, 255}));   // the neighbour

    REQUIRE(changed.setValue("color", Color{0, 0, 0, 1}).ok());
    pixels = scene.draw({32, 16});
    CHECK(same(scene.at(pixels, 4, 8), {0, 0, 51, 255}));
}

TEST_CASE("a material can add its colours to what is behind") {
    ShaderScene scene;
    const auto image = scene.texture("grey.png", solid(16, 16, {0.4f, 0.4f, 0.4f, 1}));
    const auto material = scene.material("plain", R"(#include "mutt/sprite.hlsli"
float4 shade(Sprite sprite) { return sampleSprite(sprite.uv) * sprite.tint; }
)", R"(, "blend": "add")");
    scene.sprite(image, {});
    scene.sprite(image, {}).setMaterial(material);

    const auto pixels = scene.draw({16, 16});

    CHECK(same(scene.at(pixels, 8, 8), {204, 204, 204, 255}));
}

TEST_CASE("something whose material cannot be used is magenta") {
    ShaderScene scene;
    const auto image = scene.texture("grey.png", solid(16, 16, {0.4f, 0.4f, 0.4f, 1}));
    scene.sprite(image, {}).setMaterial(scene.assets->load<MaterialAsset>("res://gone.material"));

    const auto pixels = scene.draw({16, 16});

    CHECK(same(scene.at(pixels, 8, 8), {255, 0, 255, 255}));
}

TEST_CASE("a shader works whichever parts of the sprite it uses") {
    ShaderScene scene;
    const auto image = scene.texture("white.png", solid(16, 16, Color::white()));
    const auto [name, result] =
        GENERATE(std::pair("float4(1, 1, 1, 1)", 255), std::pair("sprite.tint", 255), std::pair("sampleSprite(0)", 255),
                 std::pair("float4(1 - sprite.uv * 0.001, 0, 1)", 255), std::pair("float4(sprite.localUv, 0, 1)", 128));
    CAPTURE(name);
    scene.sprite(image, {}).setMaterial(scene.material(
        "part", std::string("#include \"mutt/sprite.hlsli\"\nfloat4 shade(Sprite sprite) { return ") + name + "; }\n",
        ""));

    const auto pixels = scene.draw({16, 16});

    CHECK(std::abs(scene.at(pixels, 8, 8).r - result) <= 8);
}

TEST_CASE("effects change the picture of the world, but not the bars beside it") {
    const std::string mode = GENERATE("letterbox", "integer");
    CAPTURE(mode);
    ShaderScene scene(R"({"resolution": {"size": [32, 32], "mode": ")" + mode + R"(", "barColor": "#0000FF"}})");
    const auto image = scene.texture("red.png", solid(16, 32, {1, 0, 0, 1}));
    // On the left half of the picture.
    scene.sprite(image, {-2.5f, 0}).transform().setScale({10, 10});
    const auto swap = scene.material("swap", R"(#include "mutt/screen.hlsli"
float4 shade(float2 uv) { return sampleScreen(float2(1 - uv.x, uv.y)).grba; }
)", "");
    Camera& camera = scene.camera();
    camera.setHeight(mode == "integer" ? 1.0f : 10.0f);
    // Red on the left becomes green on the right, and then red on the left again.
    camera.setEffects({swap});
    auto pixels = scene.drawWindow({96, 64});
    CHECK(same(scene.at(pixels, 4, 32), {0, 0, 255, 255}));
    CHECK(same(scene.at(pixels, 24, 32), {0, 0, 0, 255}));
    CHECK(same(scene.at(pixels, 72, 32), {0, 255, 0, 255}));
    CHECK(same(scene.at(pixels, 92, 32), {0, 0, 255, 255}));

    camera.setEffects({swap, swap});
    pixels = scene.drawWindow({96, 64});
    CHECK(same(scene.at(pixels, 24, 32), {255, 0, 0, 255}));
    CHECK(same(scene.at(pixels, 72, 32), {0, 0, 0, 255}));
}
