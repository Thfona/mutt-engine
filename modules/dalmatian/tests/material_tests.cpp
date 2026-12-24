#include "mutt/dalmatian/material.h"
#include "mutt/dalmatian/renderer2d.h"
#include "mutt/dalmatian/text_renderer.h"
#include "rendering_fixture.h"

using namespace mutt;
using namespace mutt::dalmatian;
using namespace mutt::dalmatian::test;

namespace {

struct Scene : Rendering<NullGpuDevice> {
    Scene() : Rendering(std::make_unique<NullGpuDevice>()) {
        write("flash.hlsl", R"(#include "mutt/sprite.hlsli"
float amount;
float4 glow;
Texture2D noise;
float4 shade(Sprite sprite) { return sampleSprite(sprite.uv) * amount + glow * sampleTexture(noise, sprite.localUv); }
)");
        write("flash.material", R"({"format": "mutt.material", "version": 1, "shader": {"path": "res://flash.hlsl"},
            "values": {"amount": 0.5, "glow": "#FF000080"}, "textures": {"noise": {"path": "res://noise.png"}}})");
        noise = texture("noise.png", solid(8, 4, Color::white()));
        image = texture("image.png", solid(16, 16, Color::white()));
        camera();
    }
    void write(const std::string& name, const std::string& text) const {
        REQUIRE(files.writeAtomic((root / name).generic_string(), std::string_view(text)).ok());
    }
    labrador::AssetRef<MaterialAsset> material(const std::string& name = "flash.material") {
        REQUIRE(assets->openIndex(labrador::IndexSource::Scan).ok());
        return assets->load<MaterialAsset>("res://" + name);
    }
    const NullGpuDevice::RecordedPass& pass() {
        frame();
        REQUIRE_FALSE(gpu->passes().empty());
        return gpu->passes().front();
    }
    static std::vector<float> floats(const ShaderUse& use) {
        std::vector<float> result(use.values.size() / sizeof(float));
        std::memcpy(result.data(), use.values.data(), use.values.size());
        return result;
    }

    labrador::AssetRef<Texture> noise;
    labrador::AssetRef<Texture> image;
};

}  // namespace

TEST_CASE("sprites with the same material are drawn together, and one with its own value alone") {
    Scene scene;
    const auto material = scene.material();
    REQUIRE(material);
    std::vector<SpriteRenderer*> sprites;
    for (int i = 0; i < 4; ++i) {
        sprites.push_back(&scene.sprite(scene.image, {static_cast<float>(i) * 0.5f, 0}));
        sprites.back()->setMaterial(material);
    }

    const auto& together = scene.pass();
    REQUIRE(together.draws.size() == 1);
    CHECK(together.draws[0].count == 4);
    CHECK(together.draws[0].program == material->shader()->program());
    // Half transparent red with premultiplied alpha.
    const std::vector<float> values = Scene::floats(together.uses.at(0));
    REQUIRE(values.size() == 8);
    CHECK(values[0] == 0.5f);
    CHECK(values[4] == Approx(128.0 / 255.0));
    CHECK(values[5] == 0.0f);
    CHECK(values[7] == Approx(128.0 / 255.0));

    REQUIRE(sprites[1]->setValue("amount", std::int64_t{1}).ok());
    const auto& apart = scene.pass();
    REQUIRE(apart.draws.size() == 3);
    CHECK(apart.draws[1].count == 1);
    CHECK(Scene::floats(apart.uses.at(1))[0] == 1.0f);
    CHECK(Scene::floats(apart.uses.at(2))[0] == 0.5f);

    sprites[1]->clearValues();
    CHECK(scene.pass().draws.size() == 1);
    CHECK(scene.log->count(beagle::Severity::Error) == 0);
}

TEST_CASE("a shader reads a texture that has no other images in it") {
    Scene scene;
    REQUIRE(scene.noise->place().textureSize.width == TexturePacker::pageSize);

    const auto material = scene.material();

    REQUIRE(material->use().textures.size() == 1);
    const TextureId own = material->use().textures[0].texture;
    CHECK(own != scene.noise->place().texture);
    CHECK(scene.gpu->readTexture(own).value() == solid(8, 4, Color::white()).pixels);
}

TEST_CASE("setting a value that a shader does not have is an error") {
    Scene scene;
    SpriteRenderer& sprite = scene.sprite(scene.image, {});
    CHECK_FALSE(sprite.setValue("amount", 1.0).ok());
    sprite.setMaterial(scene.material());

    CHECK_FALSE(sprite.setValue("amuont", 1.0).ok());
    CHECK_FALSE(sprite.setValue("amount", Vec2{1, 2}).ok());
    CHECK_FALSE(sprite.setValue("amount", std::string("much")).ok());
    CHECK(sprite.setValue("glow", Color{1, 1, 1, 1}).ok());
    CHECK(sprite.setValue("glow", collie::VarList{1.0, 2.0, 3.0, 4.0}).ok());
}

TEST_CASE("something with a material that cannot be used is still drawn") {
    Scene scene;
    SpriteRenderer& sprite = scene.sprite(scene.image, {});
    scene.write("broken.hlsl", "#include \"mutt/sprite.hlsli\"\nfloat4 shade(Sprite sprite) { return nothing; }\n");
    scene.write("broken.material",
                R"({"format": "mutt.material", "version": 1, "shader": {"path": "res://broken.hlsl"}})");
    scene.write("empty.material", "{}");
    const std::string name = GENERATE("broken.material", "empty.material", "gone.material");

    sprite.setMaterial(scene.material(name));

    const auto& pass = scene.pass();
    REQUIRE(pass.draws.size() == 1);
    CHECK(pass.draws[0].program == scene.service().renderer().missingMaterial());
    if (name == "broken.material") {
        CHECK(scene.log->contains("res://broken.hlsl:2:"));
        CHECK(scene.log->contains("undeclared identifier 'nothing'"));
        // Correcting the shader is enough.
        scene.write("broken.hlsl", "#include \"mutt/sprite.hlsli\"\nfloat4 shade(Sprite sprite) { return sprite.tint; }\n");
        scene.assets->refresh();
        CHECK(scene.pass().draws[0].program == sprite.material()->shader()->program());
    }
}

TEST_CASE("text is drawn with a material") {
    Scene scene;
    auto* text = scene.object("Text").addComponent<TextRenderer>();
    text->setText("Hello");
    text->setMaterial(scene.material());

    const auto& pass = scene.pass();

    REQUIRE(pass.draws.size() == 1);
    CHECK(pass.draws[0].use != nullptr);
}

TEST_CASE("effects go on from the picture of the world to the window, in order") {
    Scene scene;
    scene.write("wave.hlsl", R"(#include "mutt/screen.hlsli"
float strength;
float4 shade(float2 uv) { return sampleScreen(uv + float2(sin(time + uv.y * screenSize.y) * strength, 0)); }
)");
    for (const std::string name : {"one", "two", "three"}) {
        scene.write(name + ".material", R"({"format": "mutt.material", "version": 1, "shader": {"path": "res://wave.hlsl"},
            "values": {"strength": )" + std::string(name == "one" ? "1" : name == "two" ? "2" : "3") + "}}");
    }
    scene.sprite(scene.image, {});
    scene.frame();
    scene.world->each<Camera>([&](Camera& camera) {
        camera.setEffects({scene.material("one.material"), scene.material("two.material"),
                           scene.material("flash.material"), scene.material("three.material")});
    });

    scene.frame();

    const auto& passes = scene.gpu->passes();
    REQUIRE(passes.size() == 4);
    for (std::size_t i = 1; i < passes.size(); ++i) {
        // Each reads what the one before has drawn.
        CHECK(passes[i].draws.at(0).texture == passes[i - 1].target.texture);
        CHECK(Scene::floats(passes[i].uses.at(0))[0] == static_cast<float>(i));
    }
    CHECK(passes.back().target.texture == TextureId::None);
    // The third is made for sprites, so it is left out.
    CHECK(scene.log->contains("res://flash.material is made for sprites"));

    scene.world->each<Camera>([&](Camera& camera) { camera.setEffects({}); });
    scene.frame();
    CHECK(scene.gpu->passes().size() == 1);
}
