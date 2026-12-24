#include <fstream>
#include <iterator>
#include <set>

#include "mutt/dalmatian/text_renderer.h"
#include "rendering_fixture.h"

using namespace mutt;
using namespace mutt::dalmatian;
using namespace mutt::dalmatian::test;

namespace {

using Lines = std::vector<std::string>;

std::string readAll(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    REQUIRE(file);
    return {std::istreambuf_iterator<char>(file), {}};
}

const std::string engineFont = MUTT_RESOURCES "/Anta-Regular.ttf";
const std::string latinId = "000000000000000000000000000000a1";
const std::string japaneseId = "000000000000000000000000000000a2";

struct Scene : Rendering<NullGpuDevice> {
    double now = 0.0;

    explicit Scene(const std::string& settings = "{}") : Rendering(std::make_unique<NullGpuDevice>(), settings) {
        service().fonts().setClock([this] { return now; });
        gpu->setWindowSize({640, 640});
        camera().setHeight(10);
    }

    void writeFont(const std::string& name, const std::string& source, const std::string& id,
                   const std::string& fontSettings = "{}") {
        REQUIRE(files.writeAtomic((root / name).generic_string(), readAll(source)).ok());
        REQUIRE(files.writeAtomic((root / (name + ".meta")).generic_string(),
                                  R"({"format": "mutt.meta", "version": 1, "id": ")" + id +
                                      R"(", "importer": "font", "settings": )" + fontSettings + "}")
                    .ok());
    }
    labrador::AssetRef<Font> load(const std::string& name) {
        REQUIRE(assets->openIndex(labrador::IndexSource::Scan).ok());
        return assets->load<Font>("res://" + name);
    }
    TextRenderer& text(const std::string& content) {
        auto* text = object("Text").addComponent<TextRenderer>();
        text->setText(content);
        return *text;
    }
    TextFonts& fonts() { return service().fonts(); }

    // The glyphs of the last frame, in world units.
    std::vector<SpriteInstance> glyphs() const {
        std::vector<SpriteInstance> result;
        for (const auto& pass : gpu->passes()) {
            if (pass.vertices.empty()) {
                continue;
            }
            std::vector<SpriteInstance> all(pass.vertices.size() / sizeof(SpriteInstance));
            std::memcpy(all.data(), pass.vertices.data(), all.size() * sizeof(SpriteInstance));
            result.insert(result.end(), all.begin(), all.end());
        }
        return result;
    }
    // The left and right end of everything that is drawn.
    std::pair<float, float> extent() const {
        const auto all = glyphs();
        REQUIRE_FALSE(all.empty());
        std::pair<float, float> result{1e9f, -1e9f};
        for (const SpriteInstance& glyph : all) {
            result.first = std::min(result.first, glyph.position.x);
            result.second = std::max(result.second, glyph.position.x + glyph.xAxis.x);
        }
        return result;
    }
};

TextBlock block(const std::string& text, float wrapWidth = 0.0f) {
    TextBlock block;
    block.setText(text);
    block.setWrapWidth(wrapWidth);
    return block;
}

}  // namespace

TEST_CASE("text without a font uses the one of the engine, and has one glyph for each letter") {
    Scene scene;
    scene.text("Mutt");
    scene.frame();
    CHECK(scene.glyphs().size() == 4);
    CHECK(scene.log->count(beagle::Severity::Warning) == 0);
}

TEST_CASE("a line is as high as the size says, whatever the size on the screen") {
    Scene scene;
    auto& text = scene.text("one\ntwo");
    text.setSize(1.5f);
    text.setPivot({0, 0});
    const Rect bounds = text.localBounds(scene.fonts());
    CHECK(bounds.height == Approx(3.0f));
    CHECK(bounds.x == 0.0f);

    scene.frame();
    const auto [left, right] = scene.extent();
    scene.world->scene().find("Camera")->getComponent<Camera>()->setHeight(3);
    scene.frame();
    const auto [closeLeft, closeRight] = scene.extent();

    CHECK(left == Approx(closeLeft).margin(0.05));
    CHECK(right == Approx(closeRight).margin(0.05));
}

TEST_CASE("line breaks of the text are kept, including empty lines") {
    Scene scene;
    CHECK(block("a\n\nb").lines(scene.fonts()) == Lines{"a", "", "b"});
    CHECK(block("a\r\nb\n").lines(scene.fonts()) == Lines{"a", "b", ""});
    CHECK(block("a\tb").lines(scene.fonts()) == Lines{"a    b"});
    CHECK(block("").lines(scene.fonts()).empty());
}

TEST_CASE("long lines are broken between words, and long words where they no longer fit") {
    Scene scene;
    const Lines lines = block("the quick brown fox jumps over the lazy dog", 6.0f).lines(scene.fonts());
    REQUIRE(lines.size() > 2);
    std::string joined;
    for (const std::string& line : lines) {
        CHECK(block(line).size(scene.fonts()).x <= 6.05f);
        CHECK(line.front() != ' ');
        CHECK(line.back() != ' ');
        joined += (joined.empty() ? "" : " ") + line;
    }
    CHECK(joined == "the quick brown fox jumps over the lazy dog");

    const Lines parts = block("abcdefghijklmnopqrstuvwxyz", 3.0f).lines(scene.fonts());
    REQUIRE(parts.size() > 2);
    std::string word;
    for (const std::string& part : parts) {
        word += part;
    }
    CHECK(word == "abcdefghijklmnopqrstuvwxyz");
    // The box is as wide as asked, so that aligned text has something to be aligned to.
    CHECK(block("a", 3.0f).size(scene.fonts()).x == 3.0f);
}

TEST_CASE("a caret can be between any two visible characters") {
    Scene scene;
    const auto offsets = [&](const std::string& text) {
        TextBlock line = block(text);
        std::vector<std::size_t> result;
        float last = -1.0f;
        for (const TextBlock::Stop& stop : line.stops(scene.fonts(), 24.0f)) {
            result.push_back(stop.offset);
            CHECK(stop.x > last);
            last = stop.x;
        }
        return result;
    };
    using Offsets = std::vector<std::size_t>;
    CHECK(offsets("") == Offsets{0});
    CHECK(offsets("abc") == Offsets{0, 1, 2, 3});
    CHECK(offsets("a b") == Offsets{0, 1, 2, 3});
    // Letters that a font may join are still letters of their own.
    CHECK(offsets("office") == Offsets{0, 1, 2, 3, 4, 5, 6});
    // An accent of its own belongs to the letter before it.
    CHECK(offsets("ne\xCC\x81x") == Offsets{0, 1, 4, 5});
}

TEST_CASE("the last place of a caret is where the text ends") {
    Scene scene;
    TextBlock line = block("Good dog");
    const auto stops = line.stops(scene.fonts(), 24.0f);
    CHECK(stops.front().x == 0.0f);
    CHECK(stops.back().x == Approx(line.size(scene.fonts()).x).margin(0.05));
}

TEST_CASE("lines are aligned to the left, the middle, or the right of the text") {
    Scene scene;
    auto& text = scene.text("i\nwwwwwwww");
    const Rect box = text.localBounds(scene.fonts());
    const auto firstLetter = [&](TextAlign align) {
        text.setAlign(align);
        scene.frame();
        const SpriteInstance glyph = scene.glyphs().front();
        return glyph.position.x + glyph.xAxis.x * 0.5f;
    };
    CHECK(firstLetter(TextAlign::Left) == Approx(box.x).margin(0.25));
    CHECK(firstLetter(TextAlign::Center) == Approx(0).margin(0.1));
    CHECK(firstLetter(TextAlign::Right) == Approx(box.x + box.width).margin(0.25));
}

TEST_CASE("fonts are tried in order: the font, its fallbacks, those of the project, and the engine's") {
    Scene scene;
    scene.writeFont("latin.ttf", MUTT_NOTO_SANS, latinId,
                    R"({"fallbacks": [{"$asset": ")" + japaneseId + R"("}]})");
    scene.writeFont("japanese.otf", MUTT_NOTO_SANS_JP, japaneseId);
    const auto latin = scene.load("latin.ttf");
    REQUIRE(latin);
    REQUIRE(latin->settings().fallbacks.size() == 1);

    auto& text = scene.text("Mutt Привет 日本語");
    text.setFont(latin);
    scene.frame();
    CHECK(scene.glyphs().size() == 4 + 6 + 3);
    CHECK(scene.log->count(beagle::Severity::Warning) == 0);

    // The engine's font has neither.
    text.setFont({});
    scene.frame();
    CHECK(scene.log->contains("U+65E5"));
    CHECK(scene.log->contains("U+041F"));
}

TEST_CASE("the default font and the fallback fonts come from the project file") {
    Scene scene;
    scene.writeFont("latin.ttf", MUTT_NOTO_SANS, latinId);
    scene.writeFont("japanese.otf", MUTT_NOTO_SANS_JP, japaneseId);
    REQUIRE(scene.assets->openIndex(labrador::IndexSource::Scan).ok());
    scene.text("Привет 日本語");
    REQUIRE(scene.module
                ->configure(*collie::parse(R"({"defaultFont": {"path": "res://latin.ttf"},
                                               "fallbackFonts": [{"path": "res://japanese.otf"}]})"))
                .ok());
    scene.frame();
    CHECK(scene.glyphs().size() == 9);
    CHECK(scene.log->count(beagle::Severity::Warning) == 0);
}

TEST_CASE("different fonts in one line share a baseline") {
    Scene scene;
    scene.writeFont("latin.ttf", MUTT_NOTO_SANS, latinId);
    scene.writeFont("japanese.otf", MUTT_NOTO_SANS_JP, japaneseId,
                    R"({"fallbacks": [{"path": "res://latin.ttf"}]})");
    const auto japanese = scene.load("japanese.otf");
    auto& text = scene.text("H");
    text.setFont(japanese);
    const auto bottomOf = [&](const std::string& content) {
        text.setText(content);
        scene.frame();
        return scene.glyphs().back().position.y;
    };
    const float own = bottomOf("H");
    // Not in the Japanese font. Its lower edge is on the baseline too.
    CHECK(bottomOf("\u0126") == Approx(own).margin(0.04));
    // Something high in the line does not move the rest of it.
    CHECK(bottomOf("\u1EA4\u0126") == Approx(own).margin(0.04));
}

TEST_CASE("a character that no font has is drawn as a box, and reported once") {
    Scene scene;
    scene.text("a\u65E5b");
    scene.text("\u65E5");
    scene.frame();
    scene.frame();
    CHECK(scene.glyphs().size() == 4);
    CHECK(scene.log->count(beagle::Severity::Warning) == 1);
}

TEST_CASE("text is laid out and drawn again only when something changes") {
    Scene scene;
    auto& text = scene.text("Mutt");
    scene.frame();
    const std::size_t textures = scene.gpu->textureCount();
    const auto before = scene.glyphs();
    scene.frame();
    CHECK(scene.gpu->textureCount() == textures);
    CHECK(scene.fonts().openSizes() == 1);
    text.setText("Mutts");
    scene.frame();
    CHECK(scene.glyphs().size() == before.size() + 1);
}

TEST_CASE("zooming uses few sizes, and those that are not used any more are closed") {
    std::set<float> sizes;
    for (float pixels = 1.0f; pixels < 2000.0f; pixels += 0.5f) {
        const float size = TextFonts::glyphLineHeight(pixels);
        CHECK((size >= pixels - 0.02f || size == 512.0f));
        CHECK((size <= pixels * 1.15f + 1.0f || size == 8.0f));
        sizes.insert(size);
    }
    CHECK(sizes.size() < 60);
    CHECK(TextFonts::glyphLineHeight(24.0001f) == 24.0f);

    Scene scene;
    scene.text("Mutt");
    auto* camera = scene.world->scene().find("Camera")->getComponent<Camera>();
    for (const float height : {10.0f, 20.0f, 40.0f}) {
        camera->setHeight(height);
        scene.frame();
    }
    // 64, 32, and 16 pixels. The first is the size for line breaks too.
    CHECK(scene.fonts().openSizes() == 3);
    const std::size_t textures = scene.gpu->textureCount();
    scene.now = 9;
    scene.frame();
    CHECK(scene.fonts().openSizes() == 3);
    scene.now = 11;
    scene.frame();
    CHECK(scene.fonts().openSizes() == 1);
    CHECK(scene.gpu->textureCount() < textures);
    CHECK(scene.glyphs().size() == 4);
}

TEST_CASE("a pixel font is always drawn at its own size") {
    Scene scene;
    scene.writeFont("pixel.ttf", engineFont, latinId, R"({"pixelSize": 8, "filter": "nearest"})");
    const auto font = scene.load("pixel.ttf");
    REQUIRE(font);
    scene.text("Mutt").setFont(font);
    auto* camera = scene.world->scene().find("Camera")->getComponent<Camera>();
    for (const float height : {10.0f, 20.0f, 40.0f}) {
        camera->setHeight(height);
        scene.frame();
        CHECK(scene.gpu->passes().front().draws.front().filter == Filter::Nearest);
    }
    CHECK(scene.fonts().openSizes() == 1);
}

TEST_CASE("text is drawn in the same order as sprites") {
    Scene scene(R"({"layers": ["default", "front"]})");
    const auto image = scene.texture("a.png", solid(4, 4, Color::white()));
    scene.sprite(image, {0, 0}).setOrder(1);
    scene.text("a");
    scene.sprite(image, {0, 0}).setLayer("front");
    scene.text("b").setOrder(2);
    scene.frame();
    const auto& draws = scene.gpu->passes().front().draws;
    REQUIRE(draws.size() == 4);
    CHECK(draws[0].texture == draws[2].texture);
    CHECK(draws[1].texture == draws[3].texture);
    CHECK(draws[0].texture != draws[1].texture);
}

TEST_CASE("text outside the view is left out, and its box can be clicked") {
    Scene scene;
    auto& text = scene.text("Mutt");
    text.transform().setPosition({100, 0});
    scene.frame();
    CHECK(scene.glyphs().empty());
    CHECK(scene.service().drawnIn({100, 0, 0, 0}) == std::vector{text.gameObject().handle()});
    CHECK(scene.service().drawnIn({100, 5, 0, 0}).empty());
}

TEST_CASE("a new version of a font file is used at once") {
    Scene scene;
    scene.writeFont("font.ttf", engineFont, latinId);
    const auto font = scene.load("font.ttf");
    auto& text = scene.text("Привет");
    text.setFont(font);
    scene.frame();
    CHECK(scene.log->contains("U+041F"));
    const float before = text.localBounds(scene.fonts()).width;
    scene.writeFont("font.ttf", MUTT_NOTO_SANS, latinId);
    REQUIRE(scene.assets->reload("res://font.ttf").ok());
    scene.frame();
    CHECK(text.localBounds(scene.fonts()).width != before);
    CHECK(scene.glyphs().size() == 6);
}

TEST_CASE("a font file is checked when it is loaded") {
    Scene scene;
    const std::string whole = readAll(engineFont);
    const auto write = [&](const std::string& name, const std::string& bytes) {
        REQUIRE(scene.files.writeAtomic((scene.root / name).generic_string(), bytes).ok());
    };
    write("good.ttf", whole);
    write("short.ttf", whole.substr(0, 20));
    write("half.ttf", whole.substr(0, whole.size() / 2));
    write("text.ttf", "this is not a font at all");
    // A header with one empty table.
    write("empty.ttf", std::string("\x00\x01\x00\x00\x00\x01\x00\x00\x00\x00\x00\x00", 12) +
                           std::string("headxxxx\x00\x00\x00\x1C\x00\x00\x00\x00", 16));
    CHECK(scene.load("good.ttf"));
    for (const char* name : {"short.ttf", "half.ttf", "text.ttf", "empty.ttf"}) {
        CAPTURE(name);
        CHECK_FALSE(scene.load(name));
    }
}

#if MUTT_DEV
TEST_CASE("labels of debug drawing keep their size on the screen") {
    Scene scene;
    scene.world->debugDraw().setEnabled("test", true);
    auto* camera = scene.world->scene().find("Camera")->getComponent<Camera>();
    const auto heightAt = [&](float viewHeight) {
        camera->setHeight(viewHeight);
        scene.world->debugDraw().text("test", {0, 0}, "H", Color::white());
        scene.world->debugDraw().text("hidden", {0, 0}, "H", Color::white());
        scene.frame();
        const auto glyphs = scene.glyphs();
        scene.world->debugDraw().clear();
        REQUIRE(glyphs.size() == 1);
        return glyphs.front().yAxis.y / viewHeight;
    };
    const float height = heightAt(10);
    CHECK(heightAt(100) == Approx(height));
    CHECK(height * 640.0f == Approx(13).margin(3));
}
#endif
