#include "rendering_fixture.h"

using namespace mutt;
using namespace mutt::dalmatian;
using namespace mutt::dalmatian::test;

namespace {

struct Scene : Rendering<NullGpuDevice> {
    explicit Scene(const std::string& mode, PixelSize window)
        : Rendering(std::make_unique<NullGpuDevice>(),
                    R"({"resolution": {"size": [320, 180], "mode": ")" + mode + R"(", "barColor": "#FF0000FF"}})") {
        gpu->setWindowSize(window);
        camera({3, 4}).setHeight(10);
        frame();
    }
    ScreenService& screen() { return *world->service<ScreenService>(); }
    Rect shown() { return service().lastView().bounds(service().lastLayout().picture); }
};

constexpr PixelSize wide{1920, 1080};    // 16:9, the shape of the reference
constexpr PixelSize higher{1920, 1200};  // 16:10
constexpr PixelSize wider{2560, 1080};   // 21:9

}  // namespace

TEST_CASE("expand shows the whole reference area and more of the world in other shapes") {
    const auto [window, width, height] =
        GENERATE(table<PixelSize, float, float>({{wide, 160.0f / 9, 10.0f},
                                                 {higher, 160.0f / 9, 100.0f / 9},
                                                 {wider, 10.0f * 2560 / 1080, 10.0f}}));
    Scene scene("expand", window);
    CHECK(scene.shown().width == Approx(width));
    CHECK(scene.shown().height == Approx(height));
    CHECK(scene.screen().area() == Rect{0, 0, static_cast<float>(window.width), static_cast<float>(window.height)});
    CHECK(scene.gpu->passes().size() == 1);
}

TEST_CASE("letterbox shows exactly the reference shape, with bars around it") {
    const auto [window, area] = GENERATE(table<PixelSize, Rect>(
        {{wide, {0, 0, 1920, 1080}}, {higher, {0, 60, 1920, 1080}}, {wider, {320, 0, 1920, 1080}}}));
    Scene scene("letterbox", window);
    CHECK(scene.shown().width == Approx(160.0f / 9));
    CHECK(scene.shown().height == Approx(10));
    CHECK(scene.screen().area() == area);
    CHECK(scene.screen().size() == Vec2{static_cast<float>(window.width), static_cast<float>(window.height)});

    // The corners of the area are those of the view, and a point on a bar is outside.
    const Rect shown = scene.shown();
    CHECK(distance(scene.screen().toWorld(area.min()), {shown.x, shown.max().y}) < 1e-3f);
    CHECK(distance(scene.screen().fromWorld({shown.max().x, shown.y}), area.max()) < 0.02f);
    CHECK_FALSE(shown.contains(scene.screen().toWorld(area.min() - Vec2{1, 1})));
    if (window == wide) {
        CHECK(scene.gpu->passes().size() == 1);
    } else {
        REQUIRE(!scene.gpu->passes().empty());
        CHECK(scene.gpu->passes()[0].clear == Color{1, 0, 0, 1});
    }
}

TEST_CASE("integer enlarges the reference size by the largest whole number that fits") {
    const auto [window, area] = GENERATE(table<PixelSize, Rect>({{wide, {0, 0, 1920, 1080}},
                                                                 {higher, {0, 60, 1920, 1080}},
                                                                 {wider, {320, 0, 1920, 1080}},
                                                                 {{1000, 601}, {20, 30, 960, 540}}}));
    Scene scene("integer", window);
    CHECK(scene.screen().area() == area);
    // 32 pixels are one unit, whatever the height of the camera is.
    CHECK(scene.shown().width == Approx(10));
    CHECK(scene.shown().height == Approx(5.625f));

    // The world is drawn small, and then enlarged.
    REQUIRE(scene.gpu->passes().size() == 2);
    CHECK(scene.gpu->passes()[0].target.size == PixelSize{320, 180});
    const auto& last = scene.gpu->passes()[1];
    CHECK(last.target.texture == TextureId::None);
    CHECK(last.clear == Color{1, 0, 0, 1});
    CHECK(last.draws.at(0).filter == Filter::Nearest);
    CHECK(distance(scene.screen().toWorld(area.center()), scene.shown().center()) < 1e-3f);
}

TEST_CASE("integer rounds the position and zoom of the camera to whole pixels") {
    Scene scene("integer", wide);
    Camera& camera = *Camera::find(*scene.world);
    camera.transform().setPosition({1.0171f, -2.0099f});
    camera.setZoom(1.7f);
    scene.frame();
    CHECK(scene.shown().height == Approx(5.625f / 2));
    const Vec2 pixels = scene.shown().min() * 64.0f;
    CHECK(pixels.x == Approx(std::round(pixels.x)).margin(1e-3));
    CHECK(pixels.y == Approx(std::round(pixels.y)).margin(1e-3));
}

TEST_CASE("a window smaller than the reference size shows a reduced picture and warns once") {
    Scene scene("integer", {160, 100});
    scene.frame();
    CHECK(scene.screen().area() == Rect{0, 5, 160, 90});
    CHECK(scene.gpu->passes().back().draws.at(0).filter == Filter::Linear);
    CHECK(scene.log->count(beagle::Severity::Warning) == 1);
}

TEST_CASE("the small picture is kept between frames, and freed with the world") {
    Scene scene("integer", wide);
    const std::size_t count = scene.gpu->textureCount();
    scene.gpu->setWindowSize(higher);
    scene.frame();
    CHECK(scene.gpu->textureCount() == count);
    scene.world.reset();
    CHECK(scene.gpu->textureCount() == count - 1);
}

TEST_CASE("a resolution without a size is refused") {
    Scene scene("expand", wide);
    const auto size = GENERATE("[0, 180]", "[320, 0.2]", "[320, 20000]");
    const auto settings = scene.module->configure(
        *collie::parse(R"({"resolution": {"size": )" + std::string(size) + "}}"));
    REQUIRE_FALSE(settings.ok());
    CHECK(settings.error().text().find("rendering.resolution.size") != std::string::npos);
}
