#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <format>
#include <string>
#include <vector>

#include "image_compare.h"
#include "mutt/basenji/assert.h"
#include "mutt/collie/value.h"
#include "mutt/dalmatian/camera.h"
#include "mutt/dalmatian/rendering_service.h"
#include "mutt/kelpie/tools.h"
#include "mutt/kelpie/workspace.h"

using namespace mutt;
using namespace mutt::dalmatian;
using namespace mutt::terrier;

namespace {

Result<kelpie::Reply> run(const std::vector<kelpie::Tool>& tools, const std::string& name, const std::string& arguments) {
    const auto tool = std::ranges::find(tools, name, &kelpie::Tool::name);
    REQUIRE(tool != tools.end());
    const collie::Value values = collie::parse(arguments).value();
    return tool->run(kelpie::Arguments(*values.asObject()));
}

}  // namespace

TEST_CASE("an assistant sees the same picture of a level as the player") {
    basenji::setMainThread();
    const auto gpu = createOffscreenGpuDevice();
    REQUIRE(gpu.ok());
    HeadlessOptions options;
    options.copyOf = std::string(MUTT_SAMPLES_FOLDER) + "/good_boy";
    options.gpu = gpu->get();
    HeadlessEngine engine(std::move(options));
    engine.loadScene("res://scenes/level1.scene");
    const PixelSize size{960, 540};
    const Image expected = drawImage(engine, **gpu, size);
    const View view =
        Camera::find(engine.world())->view(1.0f, engine.world().service<RenderingService>()->layoutFor(size));

    kelpie::Workspace workspace({.folder = engine.projectFolder()});
    const auto tools = kelpie::makeTools(workspace);
    const auto reply = run(tools, "draw_scene",
                           std::format(R"({{"path": "res://scenes/level1.scene", "center": [{}, {}], "height": {}}})",
                                       view.position.x, view.position.y, view.height));

    REQUIRE(reply.ok());
    const Image image = decodePng(reply->picture).value();
    REQUIRE(image.size.width == size.width);
    REQUIRE(image.size.height == size.height);
    CHECK(image == expected);
}

TEST_CASE("an assistant can look at a menu, and at a single object") {
    basenji::setMainThread();
    HeadlessOptions options;
    options.copyOf = std::string(MUTT_SAMPLES_FOLDER) + "/good_boy";
    HeadlessEngine engine(std::move(options));
    kelpie::Workspace workspace({.folder = engine.projectFolder()});
    const auto tools = kelpie::makeTools(workspace);

    const auto menu =
        run(tools, "draw_scene", R"({"path": "res://scenes/menu.scene", "object": "Menu", "width_pixels": 640})");
    REQUIRE(menu.ok());
    const Image image = decodePng(menu->picture).value();
    CHECK(image.size.width == 640);
    CHECK(image.size.height == 360);
    // Something is drawn over the plain background.
    CHECK(std::ranges::count(image.pixels, image.pixels.front()) < static_cast<std::ptrdiff_t>(image.pixels.size()) / 2);

    const auto dog = run(tools, "draw_scene", R"({"path": "res://prefabs/bone.prefab"})");
    REQUIRE(dog.ok());
    CHECK(dog->data.asObject()->find("pixelsPerUnit")->number() > 100);
}

TEST_CASE("pictures of a game that an assistant plays match the reference images") {
    basenji::setMainThread();
    HeadlessOptions options;
    options.copyOf = std::string(MUTT_SAMPLES_FOLDER) + "/good_boy";
    HeadlessEngine engine(std::move(options));  // only for its copy of the project
    kelpie::Workspace workspace({.folder = engine.projectFolder()});
    const auto tools = kelpie::makeTools(workspace);
    const auto play = [&](const std::string& game, const std::string& steps) {
        REQUIRE(run(tools, "play_game", std::format(R"({{"game": "{}", "steps": [{}]}})", game, steps)).ok());
    };
    const auto press = [](const std::string& input) {
        return std::format(R"({{"press": ["{}"], "frames": 2}}, {{"release": ["{}"], "frames": 2}}, )", input, input);
    };
    const auto check = [&](const std::string& game, const std::string& name) {
        INFO(name);
        const auto reply = run(tools, "game_picture", R"({"game": ")" + game + R"("})");
        REQUIRE(reply.ok());
        CHECK(compareWithReference(decodePng(reply->picture).value(), name) == "");
    };

    REQUIRE(run(tools, "start_game", "{}").ok());
    play("game1", R"({"frames": 30})");
    check("game1", "good_boy_menu");
    play("game1", press("key:Down") + press("key:Enter") + R"({"frames": 6})");
    check("game1", "good_boy_options");

    REQUIRE(run(tools, "start_game", R"({"scene": "res://scenes/level1.scene"})").ok());
    play("game2", R"({"frames": 30}, )" + press("key:Escape") + R"({"frames": 5})");
    check("game2", "good_boy_pause");
}
