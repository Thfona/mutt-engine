#include "mutt/dalmatian/lights.h"
#include "rendering_fixture.h"

using namespace mutt;
using namespace mutt::dalmatian;
using namespace mutt::dalmatian::test;

namespace {

struct Scene : Rendering<NullGpuDevice> {
    explicit Scene(const std::string& settings = R"({"layers": ["a", "b", "c", "d", "e", "default"]})")
        : Rendering(std::make_unique<NullGpuDevice>(), settings) {
        image = texture("image.png", solid(8, 8, Color::white()));
        camera();
    }
    void spriteOn(const std::string& layer) { sprite(image, {}).setLayer(layer); }
    PointLight& light(Vec2 position, const std::vector<std::string>& layers = {}) {
        PointLight& light = *object("Light", position).addComponent<PointLight>();
        light.setLayers(layers);
        return light;
    }
    // The passes before the picture, which draw lights.
    std::size_t lightPasses() {
        frame();
        return gpu->passes().size() - 1;
    }
    labrador::AssetRef<Texture> image;
};

}  // namespace

TEST_CASE("a world without lights costs nothing more than before") {
    Scene scene;
    scene.spriteOn("default");
    CHECK(scene.lightPasses() == 0);
    const std::size_t textures = scene.gpu->textureCount();
    const ProgramId program = scene.gpu->passes().back().draws[0].program;

    PointLight& light = scene.light({});
    CHECK(scene.lightPasses() == 1);
    CHECK(scene.gpu->textureCount() == textures + 1);
    CHECK(scene.gpu->passes().front().target.size == PixelSize{640, 360});
    CHECK(scene.gpu->passes().back().draws[0].program != program);

    light.setEnabled(false);
    CHECK(scene.lightPasses() == 0);
    CHECK(scene.gpu->textureCount() == textures);
    CHECK(scene.gpu->passes().back().draws[0].program == program);
}

TEST_CASE("lights outside the view are skipped, but it stays dark") {
    Scene scene;
    scene.spriteOn("default");
    scene.light({1000, 0});
    CHECK(scene.lightPasses() == 1);
    CHECK(scene.gpu->passes().front().draws.empty());
    scene.light({1, 0});
    CHECK(scene.lightPasses() == 1);
    CHECK(scene.gpu->passes().front().draws[0].count == 1);
}

TEST_CASE("layers with the same lights share a texture, and only four are possible") {
    Scene scene;
    for (const char* layer : {"a", "b", "c", "d"}) {
        scene.spriteOn(layer);
    }
    scene.light({});
    CHECK(scene.lightPasses() == 1);
    scene.light({}, {"a"});
    CHECK(scene.lightPasses() == 2);
    scene.light({}, {"b"});
    scene.light({}, {"c"});
    CHECK(scene.lightPasses() == 4);
    CHECK(scene.log->count(beagle::Severity::Error) == 0);
    // Nothing is drawn on this layer, so it needs no texture.
    scene.light({}, {"e"});
    CHECK(scene.lightPasses() == 4);
    scene.spriteOn("e");
    CHECK(scene.lightPasses() == 4);
    CHECK(scene.log->count(beagle::Severity::Error) == 1);
}

TEST_CASE("of several ambient lights, the one that was enabled last is used") {
    Scene scene;
    scene.spriteOn("default");
    auto& day = *scene.object("Day").addComponent<AmbientLight>();
    day.setColor({1, 1, 0, 1});
    auto& night = *scene.object("Night").addComponent<AmbientLight>();
    night.setColor({0, 0, 1, 0.5f});
    night.setIntensity(0.5f);
    const auto color = [&] {
        scene.frame();
        return *scene.gpu->passes().front().clear;
    };
    CHECK(color() == Color{0, 0, 0.25f, 1});
    day.setEnabled(false);
    day.setEnabled(true);
    CHECK(color() == Color{1, 1, 0, 1});
    day.setEnabled(false);
    CHECK(color() == Color{0, 0, 0.25f, 1});
}

TEST_CASE("a layer that is not lit needs no light") {
    Scene scene(R"({"layers": ["default", {"name": "eyes", "lit": false, "sort": "vertical"}]})");
    scene.spriteOn("eyes");
    scene.light({});
    CHECK(scene.lightPasses() == 0);
    scene.spriteOn("default");
    CHECK(scene.lightPasses() == 1);
}
