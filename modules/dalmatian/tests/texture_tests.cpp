#include "rendering_fixture.h"

using namespace mutt;
using namespace mutt::dalmatian;
using namespace mutt::dalmatian::test;

namespace {
struct Scene : Rendering<NullGpuDevice> {
    Scene() : Rendering(std::make_unique<NullGpuDevice>()) {}
};
}  // namespace

TEST_CASE("a PNG file keeps its pixels") {
    Image image = solid(3, 2, Color{1, 0.5f, 0, 0.5f});
    setPixel(image, 2, 1, Color{0, 0, 1, 1});
    const auto bytes = encodePng(image);
    REQUIRE(bytes.ok());
    CHECK(*decodePng(*bytes) == image);
}

TEST_CASE("a file that is not a PNG is refused") {
    const std::string text = "not an image";
    CHECK_FALSE(decodePng(std::as_bytes(std::span(text))).ok());
    CHECK_FALSE(decodePng({}).ok());
}

TEST_CASE("an image that is too large is refused before it is unpacked") {
    auto bytes = encodePng(solid(1, 1, Color{1, 1, 1, 1})).value();
    bytes[18] = std::byte{0x40};  // a width of 16385, which does not fit the rest of the file
    const auto result = decodePng(bytes);
    REQUIRE_FALSE(result.ok());
    CHECK(result.error().text().find("at most 16384") != std::string::npos);
}

TEST_CASE("a loaded texture has premultiplied colours and the settings of its meta file") {
    Scene scene;
    const auto plain = scene.texture("plain.png", solid(2, 2, Color{1, 1, 1, 128.0f / 255.0f}));
    REQUIRE(plain);
    CHECK(plain->size() == PixelSize{2, 2});
    CHECK(plain->filter() == Filter::Nearest);
    CHECK(plain->wrap() == Wrap::Clamp);
    const auto pixels = *scene.gpu->readTexture(plain->place().texture);
    // A small image shares its texture.
    const TexturePlace& place = plain->place();
    const auto first = static_cast<std::size_t>(place.y * place.textureSize.width + place.x) * 4;
    CHECK(pixels[first] == std::byte{128});
    CHECK(pixels[first + 3] == std::byte{128});

    const auto smooth = scene.texture("smooth.png", solid(2, 2, Color::white()), R"({
        "format": "mutt.meta", "version": 1, "id": "00000000000000000000000000000001", "importer": "texture",
        "settings": {"filter": "linear", "wrap": "repeat"}})");
    REQUIRE(smooth);
    CHECK(smooth->filter() == Filter::Linear);
    CHECK(smooth->wrap() == Wrap::Repeat);
}

TEST_CASE("a missing texture is replaced by a checkerboard") {
    Scene scene;
    const auto missing = scene.assets->load<Texture>("res://missing.png", "a test");
    REQUIRE(missing.get());
    CHECK(missing->size() == PixelSize{32, 32});
    CHECK((*scene.gpu->readTexture(missing->place().texture))[0] == std::byte{255});
    CHECK(scene.log->count(beagle::Severity::Error) == 1);
}

TEST_CASE("a texture without references is freed") {
    Scene scene;
    const std::size_t before = scene.gpu->textureCount();
    auto image = scene.texture("image.png", solid(2, 2, Color::white()));
    CHECK(scene.gpu->textureCount() == before + 1);
    image = {};
    scene.assets->collect();
    CHECK(scene.gpu->textureCount() == before);
}

TEST_CASE("a large image is sent to the GPU in strips, and is complete in the end") {
    Scene scene;
    const std::size_t before = scene.gpu->textureCount();
    Image image = solid(1100, 64, Color::white());
    setPixel(image, 0, 63, Color{1, 0, 0, 1});
    REQUIRE(scene.files.writeAtomic((scene.root / "large.png").generic_string(), *encodePng(image)).ok());
    REQUIRE(scene.assets->openIndex(labrador::IndexSource::Scan).ok());
    const std::vector<std::string> paths{"res://large.png"};
    const std::size_t strip = 1100 * 4 * 10;

    const auto load = scene.assets->loadAsync(paths);
    int frames = 0;
    for (; frames < 50 && !load->isReady(); ++frames) {
        scene.assets->updateLoading({.seconds = 1.0, .uploadBytes = strip});
    }

    REQUIRE(load->isReady());
    CHECK(frames >= 7);
    const auto texture = scene.assets->load<Texture>("res://large.png");
    CHECK(*scene.gpu->readTexture(texture->place().texture) == image.pixels);
    CHECK(scene.gpu->textureCount() == before + 1);
}

TEST_CASE("an image that is needed halfway through its upload is finished at once") {
    Scene scene;
    const std::size_t before = scene.gpu->textureCount();
    const Image image = solid(1100, 64, Color{0, 1, 0, 1});
    REQUIRE(scene.files.writeAtomic((scene.root / "large.png").generic_string(), *encodePng(image)).ok());
    REQUIRE(scene.assets->openIndex(labrador::IndexSource::Scan).ok());
    const std::vector<std::string> paths{"res://large.png"};
    const auto load = scene.assets->loadAsync(paths);
    for (int i = 0; i < 4; ++i) {
        scene.assets->updateLoading({.seconds = 1.0, .uploadBytes = 1100 * 4 * 10});
    }
    REQUIRE_FALSE(load->isReady());
    CHECK(scene.gpu->textureCount() == before + 1);

    const auto texture = scene.assets->load<Texture>("res://large.png");

    CHECK(*scene.gpu->readTexture(texture->place().texture) == image.pixels);
    CHECK(scene.gpu->textureCount() == before + 1);
}
