#include "rendering_fixture.h"

using namespace mutt;
using namespace mutt::dalmatian;
using namespace mutt::dalmatian::test;

namespace {

struct Scene : Rendering<NullGpuDevice> {
    using Rendering::Rendering;
    Scene() : Rendering(std::make_unique<NullGpuDevice>()) {}

    // The sprites in the order in which they are drawn.
    std::vector<SpriteInstance> drawn() {
        frame();
        REQUIRE_FALSE(gpu->passes().empty());
        const auto& pass = gpu->passes().front();
        std::vector<SpriteInstance> sprites(pass.vertices.size() / sizeof(SpriteInstance));
        if (!sprites.empty()) {
            std::memcpy(sprites.data(), pass.vertices.data(), pass.vertices.size());
        }
        return sprites;
    }
    // Their horizontal centres, which the tests use as names.
    std::vector<int> order() {
        std::vector<int> result;
        for (const SpriteInstance& sprite : drawn()) {
            result.push_back(static_cast<int>(std::lround(sprite.position.x + sprite.xAxis.x * 0.5f)));
        }
        return result;
    }
    const std::vector<DrawCall>& draws() const { return gpu->passes().front().draws; }
};
using Order = std::vector<int>;

}  // namespace

TEST_CASE("a sprite covers its region in pixels divided by pixelsPerUnit") {
    Scene scene;
    scene.camera();
    const auto image = scene.texture("image.png", solid(64, 32, Color::white()));
    SpriteRenderer& sprite = scene.sprite(image, {1, 2});

    SpriteInstance drawn = scene.drawn().at(0);
    CHECK(drawn.position == Vec2{0, 1.5f});
    CHECK(drawn.xAxis == Vec2{2, 0});
    CHECK(drawn.yAxis == Vec2{0, 1});

    sprite.setRegion(Rect{32, 0, 16, 16});
    sprite.setPivot({0, 0});
    sprite.setFlipX(true);
    sprite.setTint({1, 0, 0, 0.5f});
    drawn = scene.drawn().at(0);
    CHECK(drawn.position == Vec2{1, 2});
    CHECK(drawn.xAxis == Vec2{0.5f, 0});
    CHECK(drawn.left == 0.75f);
    CHECK(drawn.right == 0.5f);
    CHECK(drawn.top == 0.0f);
    CHECK(drawn.bottom == 0.5f);
    CHECK(drawn.tint == Color{1, 0, 0, 0.5f}.toRgba8());
}

TEST_CASE("a sprite without an image draws nothing") {
    Scene scene;
    scene.camera();
    scene.object("Empty").addComponent<SpriteRenderer>();
    CHECK(scene.drawn().empty());
}

TEST_CASE("sprites are drawn by layer, then order, then age") {
    Scene scene;
    scene.camera();
    const auto image = scene.texture("image.png", solid(8, 8, Color::white()));
    scene.sprite(image, {0, 0}).setLayer("front");
    scene.sprite(image, {1, 0}).setOrder(5);
    scene.sprite(image, {2, 0});
    scene.sprite(image, {3, 0});
    scene.sprite(image, {4, 0}).setLayer("back");
    scene.sprite(image, {5, 0}).setOrder(-1);
    CHECK(scene.order() == Order{4, 5, 2, 3, 1, 0});
}

TEST_CASE("textures in mixed order draw in the right order and share only neighbouring draw calls") {
    Scene scene;
    scene.camera();
    const auto a = scene.texture("a.png", solid(8, 8, Color::white()));
    const auto b = scene.texture("b.png", solid(8, 8, Color::black()));
    int x = 0;
    for (const auto& image : {a, a, b, a, b, b}) {
        scene.sprite(image, {static_cast<float>(x++), 0});
    }
    CHECK(scene.order() == Order{0, 1, 2, 3, 4, 5});
    REQUIRE(scene.draws().size() == 4);
    CHECK(scene.draws()[0].count == 2);
    CHECK(scene.draws()[0].texture == a->id());
    CHECK(scene.draws()[1].texture == b->id());
    CHECK(scene.draws()[3].first == 4);
    CHECK(scene.draws()[3].count == 2);
}

TEST_CASE("10,000 sprites with one texture use fewer than 10 draw calls") {
    Scene scene;
    scene.camera().setHeight(200);
    const auto image = scene.texture("image.png", solid(8, 8, Color::white()));
    for (int i = 0; i < 10000; ++i) {
        scene.sprite(image, {static_cast<float>(i % 100) - 50.0f, static_cast<float>(i / 100) - 50.0f});
    }
    CHECK(scene.drawn().size() == 10000);
    CHECK(scene.draws().size() < 10);
    CHECK(scene.service().renderer().statistics().sprites == 10000);
}

TEST_CASE("an item with many instances keeps its place between two single sprites") {
    Scene scene;
    scene.camera();
    const auto image = scene.texture("image.png", solid(8, 8, Color::white()));
    struct Row final : RenderSource {
        labrador::AssetRef<Texture> image;
        std::uint64_t creation = 0;
        void collect(corgi::World&, const CollectContext&, RenderList& list) override {
            std::vector<SpriteInstance> sprites;
            for (int x = 10; x < 13; ++x) {
                sprites.push_back(makeSprite(Affine2{}, {static_cast<float>(x) - 0.5f, 0, 1, 1}, {0, 0, 8, 8},
                                             image->size(), Color::white()));
            }
            list.add({1, 0, creation}, Material::of(*image), sprites);
        }
    };
    scene.sprite(image, {1, 0});
    auto row = std::make_unique<Row>();
    row->image = image;
    row->creation = scene.object("Row").addComponent<Camera>()->creationIndex();
    scene.service().addSource(std::move(row));
    scene.sprite(image, {2, 0});
    CHECK(scene.order() == Order{1, 10, 11, 12, 2});
}

TEST_CASE("sprites outside the view are skipped") {
    Scene scene;
    scene.camera({100, 0}).setHeight(10);  // 17.8 units wide
    const auto image = scene.texture("image.png", solid(32, 32, Color::white()));
    scene.sprite(image, {0, 0});
    scene.sprite(image, {100, 0});
    scene.sprite(image, {109, 0});
    scene.sprite(image, {110, 0});
    scene.sprite(image, {101, 5.4f});
    scene.sprite(image, {101, 5.6f});
    CHECK(scene.order() == Order{100, 109, 101});
}

TEST_CASE("inactive objects are not drawn") {
    Scene scene;
    scene.camera();
    const auto image = scene.texture("image.png", solid(8, 8, Color::white()));
    scene.sprite(image, {1, 0}).setEnabled(false);
    scene.sprite(image, {2, 0}).gameObject().setActive(false);
    scene.sprite(image, {3, 0});
    CHECK(scene.order() == Order{3});
}

TEST_CASE("an unknown layer is reported once and drawn in the default one") {
    Scene scene;
    scene.camera();
    const auto image = scene.texture("image.png", solid(8, 8, Color::white()));
    scene.sprite(image, {1, 0}).setLayer("nope");
    scene.sprite(image, {2, 0}).setLayer("front");
    scene.sprite(image, {3, 0}).setLayer("back");
    CHECK(scene.order() == Order{3, 1, 2});
    CHECK(scene.order() == Order{3, 1, 2});
    CHECK(scene.log->count(beagle::Severity::Error) == 1);
}

TEST_CASE("debug lines are drawn on top") {
    Scene scene;
    scene.camera();
    scene.world->debugDraw().setEnabled("test", true);
    scene.world->debugDraw().line("test", {0, 0}, {1, 1}, Color::white());
    scene.frame();
    CHECK(scene.gpu->passes().size() == (MUTT_DEV ? 2 : 1));
}

TEST_CASE("invalid rendering settings are refused") {
    NullGpuDevice gpu;
    const auto configure = [&](const char* text) {
        DalmatianModule module(gpu);
        collie::TypeRegistry registry;
        module.registerTypes(registry);
        return module.configure(*collie::parse(text)).ok();
    };
    CHECK(configure("{}"));
    CHECK_FALSE(configure(R"({"layers": []})"));
    CHECK_FALSE(configure(R"({"layers": ["a", "a"]})"));
    CHECK(gpu.programCount() == 0);
}

TEST_CASE("the objects in an area are found from front to back by what they draw") {
    Scene scene;
    scene.camera();
    const auto image = scene.texture("image.png", solid(32, 32, Color::white()));
    SpriteRenderer& back = scene.sprite(image, {0, 0});
    SpriteRenderer& front = scene.sprite(image, {0.5f, 0});
    back.transform().setRotation(45);
    scene.frame();  // new objects take part from the next frame on
    auto& service = *back.world().service<RenderingService>();
    const auto handles = [](auto&... sprites) {
        return std::vector<Handle<corgi::GameObject>>{sprites.gameObject().handle()...};
    };

    CHECK(service.drawnIn({0.1f, 0, 0, 0}) == handles(front, back));
    CHECK(service.drawnIn({-0.45f, 0.45f, 0, 0}).empty());  // a corner that turned away
    CHECK(service.drawnIn({-5, -5, 4.5f, 10}) == handles(back));

    CHECK(service.drawnBounds(handles(front)) == Rect{0, -0.5f, 1, 1});
    CHECK_FALSE(service.drawnBounds({}));
    const auto shapes = service.drawnShapes(handles(front, back));
    REQUIRE(shapes.size() == 2);
    REQUIRE(shapes[1].size() == 1);
    CHECK(mutt::distance(shapes[1][0][0], {0, -std::sqrt(0.5f)}) < 1e-5f);
}
