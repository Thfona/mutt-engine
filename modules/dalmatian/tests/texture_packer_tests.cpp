#include "mutt/dalmatian/texture_packer.h"

#include <random>

#include "rendering_fixture.h"

using namespace mutt;
using namespace mutt::dalmatian;
using namespace mutt::dalmatian::test;

namespace {

struct Scene : Rendering<NullGpuDevice> {
    Scene() : Rendering(std::make_unique<NullGpuDevice>()) {}
    // The drawn colour at a position in an image, which may be in its border.
    std::uint32_t pixel(const Texture& texture, int x, int y) {
        return pixelAt(*gpu, texture.place(), x, y);
    }
    static std::uint32_t pixelAt(NullGpuDevice& gpu, const TexturePlace& place, int x, int y) {
        const auto pixels = *gpu.readTexture(place.texture);
        std::uint32_t color = 0;
        std::memcpy(&color,
                    &pixels[static_cast<std::size_t>((place.y + y) * place.textureSize.width + place.x + x) * 4], 4);
        return color;
    }
};

std::string meta(int id, const std::string& settings) {
    return R"({"format": "mutt.meta", "version": 1, "id": "0000000000000000000000000000000)" + std::to_string(id) +
           R"(", "importer": "texture", "settings": )" + settings + "}";
}

}  // namespace

TEST_CASE("small images share a texture, and others do not") {
    Scene scene;
    const Image small = solid(8, 8, Color::white());
    const auto a = scene.texture("a.png", small);
    const auto b = scene.texture("b.png", solid(512, 512, Color::white()));
    const auto large = scene.texture("large.png", solid(513, 8, Color::white()));
    const auto repeats = scene.texture("repeats.png", small, meta(1, R"({"wrap": "repeat"})"));
    const auto alone = scene.texture("alone.png", small, meta(2, R"({"pack": false})"));
    const auto smooth = scene.texture("smooth.png", small, meta(3, R"({"filter": "linear"})"));

    CHECK(a->place().texture == b->place().texture);
    for (const auto& other : {large, repeats, alone, smooth}) {
        CAPTURE(other.path());
        CHECK(other->place().texture != a->place().texture);
    }
    CHECK(large->place().textureSize == PixelSize{513, 8});
    CHECK(smooth->place().textureSize == PixelSize{2048, 2048});
}

TEST_CASE("the edge of a packed image is repeated around it") {
    Scene scene;
    Image image = solid(3, 3, Color::white());
    setPixel(image, 0, 0, Color{1, 0, 0, 1});
    setPixel(image, 2, 1, Color{0, 0, 1, 1});
    const auto texture = scene.texture("a.png", image);
    CHECK(scene.pixel(*texture, -2, -2) == Color{1, 0, 0, 1}.toRgba8());
    CHECK(scene.pixel(*texture, 0, -1) == Color{1, 0, 0, 1}.toRgba8());
    CHECK(scene.pixel(*texture, 4, 1) == Color{0, 0, 1, 1}.toRgba8());
    CHECK(scene.pixel(*texture, 1, 4) == Color::white().toRgba8());
}

TEST_CASE("packed images never overlap, however their sizes are mixed") {
    Skyline free(2048);
    std::mt19937 random(7);
    std::vector<Rect> places;
    std::int64_t used = 0;
    for (;;) {
        const PixelSize size{static_cast<int>(random() % 300) + 1, static_cast<int>(random() % 300) + 1};
        const auto position = free.add(size);
        if (!position) {
            break;
        }
        places.push_back({static_cast<float>(position->x), static_cast<float>(position->y),
                          static_cast<float>(size.width), static_cast<float>(size.height)});
        used += std::int64_t{size.width} * size.height;
    }
    CHECK(used * 10 > std::int64_t{2048} * 2048 * 7);  // at most 30% is wasted
    int problems = 0;
    for (std::size_t i = 0; i < places.size(); ++i) {
        const Rect& a = places[i];
        problems += a.x < 0 || a.y < 0 || a.x + a.width > 2048 || a.y + a.height > 2048;
        for (std::size_t j = 0; j < i; ++j) {
            const Rect& b = places[j];
            problems += a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height;
        }
    }
    CHECK(problems == 0);
}

TEST_CASE("a page is freed with its last image, and sparse pages are combined after a scene change") {
    Scene scene;
    basenji::setMainThread();
    const auto packer = TexturePacker::create(*scene.gpu);
    const std::size_t before = scene.gpu->textureCount();
    // Nine of these fill a page.
    std::vector<std::shared_ptr<PackedImage>> images;
    for (int i = 0; i < 18; ++i) {
        images.push_back(*packer->add(solid(512, 512, Color{static_cast<float>(i) / 32.0f, 0, 0, 1}), Filter::Nearest));
    }
    REQUIRE(packer->pageCount() == 2);
    REQUIRE(packer->combinePages().ok());
    CHECK(packer->pageCount() == 2);

    images.erase(images.begin() + 2, images.begin() + 16);  // two on each page remain
    REQUIRE(packer->combinePages().ok());
    CHECK(packer->pageCount() == 1);
    CHECK(scene.gpu->textureCount() == before + 1);
    int color = 0;
    for (const auto& image : images) {
        const Color expected{static_cast<float>(color) / 32.0f, 0, 0, 1};
        CHECK(Scene::pixelAt(*scene.gpu, image->place(), 100, 511) == expected.toRgba8());
        CHECK(Scene::pixelAt(*scene.gpu, image->place(), -2, 513) == expected.toRgba8());
        color += color == 1 ? 15 : 1;
    }

    images.clear();
    CHECK(packer->pageCount() == 0);
    CHECK(scene.gpu->textureCount() == before);
}

TEST_CASE("an image that was changed on disk keeps its place if its size is the same") {
    Scene scene;
    const auto texture = scene.texture("a.png", solid(8, 8, Color::white()));
    const auto neighbour = scene.texture("b.png", solid(8, 8, Color::white()));
    const TexturePlace place = texture->place();

    scene.texture("a.png", solid(8, 8, Color::black()));
    CHECK(texture->place() == place);
    CHECK(scene.pixel(*texture, 0, 0) == Color::black().toRgba8());
    CHECK(scene.pixel(*neighbour, 0, 0) == Color::white().toRgba8());

    scene.texture("a.png", solid(16, 8, Color::black()));
    CHECK(texture->size() == PixelSize{16, 8});
    CHECK(texture->place() != place);
}
