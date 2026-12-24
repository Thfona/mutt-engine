#include <algorithm>
#include <catch2/catch_test_macros.hpp>

#include "mutt/beagle/profiler.h"
#include "mutt/corgi/game_object.h"
#include "mutt/corgi/resource_report.h"
#include "mutt/dalmatian/image.h"
#include "mutt/terrier/headless_engine.h"

// Captures and the resource report, which need every module. See docs/specs/beagle.md §3.

using namespace mutt;
using namespace mutt::terrier;

namespace {

constexpr const char* script = R"(World.defineEvent("Bark", {}) local Dog = {}

function Dog:OnStart()
    self:subscribe("Bark", function() end)
    self:start(function()
        while true do Wait.frame() end
    end)
    self:every(0.001, function() end)
end

function Dog:OnUpdate(dt)
    self.gameObject:emit("Bark")
end

return Dog
)";

std::string square() {
    dalmatian::Image image{{32, 32}, std::vector<std::byte>(std::size_t{32} * 32 * 4, std::byte{255})};
    const auto bytes = dalmatian::encodePng(image);
    REQUIRE(bytes.ok());
    return {reinterpret_cast<const char*>(bytes->data()), bytes->size()};
}

constexpr const char* scene = R"({"format": "mutt.scene", "version": 1, "objects": [
  {"id": "0000000000000001", "name": "Dog", "components": [
    {"id": "0000000000000002", "type": "SpriteRenderer", "properties": {"sprite": {"path": "res://dog.png"}}},
    {"id": "0000000000000003", "type": "Script", "properties": {"script": {"path": "res://dog.lua"}}}]},
  {"id": "0000000000000004", "name": "Ghost", "components": [
    {"id": "0000000000000005", "type": "SpriteRenderer", "properties": {"sprite": {"path": "res://ghost.png"}}}]}]})";

HeadlessEngine makeEngine() {
    return HeadlessEngine({.files = {{"dog.lua", script}, {"dog.png", square()}, {"a.scene", scene}}});
}

}  // namespace

#if MUTT_DEV
TEST_CASE("a capture shows the time of phases, systems, and functions of scripts") {
    HeadlessEngine engine = makeEngine();
    engine.loadScene("res://a.scene");
    engine.run(3);
    beagle::Profiler profiler;
    profiler.start(4);
    for (int i = 0; i < 5; ++i) {
        profiler.nextFrame();
        const beagle::ProfilerScope recording(&profiler);
        engine.run(1);
    }

    const beagle::ProfileCapture& capture = profiler.capture();
    const auto callsOf = [&](beagle::ProfileKind kind, std::string_view name) -> std::size_t {
        const auto totals = beagle::profileTotals(capture, kind);
        const auto it = std::ranges::find(totals, name, &beagle::ProfileTotal::name);
        return it != totals.end() ? it->calls : 0;
    };
    REQUIRE(capture.frames.size() == 4);
    CHECK(callsOf(beagle::ProfileKind::Phase, "Update") == 4);
    CHECK(callsOf(beagle::ProfileKind::Phase, "Render") == 4);
    CHECK(callsOf(beagle::ProfileKind::Script, "res://dog.lua: OnUpdate") == 4);
    CHECK(callsOf(beagle::ProfileKind::Script, "res://dog.lua:4") == 4);
    CHECK(callsOf(beagle::ProfileKind::Script, "res://dog.lua:5: task") == 4);
    CHECK(callsOf(beagle::ProfileKind::Script, "res://dog.lua:8") > 4);
    const auto systems = beagle::profileTotals(capture, beagle::ProfileKind::System);
    CHECK_FALSE(systems.empty());
    for (const beagle::ProfileTotal& system : systems) {
        CHECK(system.name.find(':') == std::string::npos);
        CHECK(system.name.find(' ') == std::string::npos);
    }
}
#endif

TEST_CASE("the resource report tells the memory of assets, what holds them, and what did not load") {
    HeadlessEngine engine = makeEngine();
    corgi::World& world = engine.loadScene("res://a.scene");
    engine.run(1);

    const corgi::ReportedWorld worlds[] = {{&world, "Game"}};
    const corgi::ResourceReport report = corgi::resourceReport(world.assets(), worlds);

    const auto image = std::ranges::find(report.assets, "res://dog.png", &corgi::ResourceReport::Asset::path);
    REQUIRE(image != report.assets.end());
    CHECK(image->type == "Texture");
    CHECK(image->memory.gpu == std::size_t{32} * 32 * 4);
    CHECK(image->references >= 1);
    CHECK(image->holders == std::vector<std::string>{"Game: Dog: SpriteRenderer.sprite"});
    CHECK(report.total.gpu >= image->memory.gpu);
    const auto code = std::ranges::find(report.assets, "res://dog.lua", &corgi::ResourceReport::Asset::path);
    REQUIRE(code != report.assets.end());
    CHECK(code->memory.main == std::string_view(script).size());
    REQUIRE(report.failures.size() == 1);
    CHECK(report.failures[0].path == "res://ghost.png");
    CHECK(report.failures[0].type == "Texture");
    CHECK(report.failures[0].reason == "file not found");
}
