#include "ui_fixture.h"

using namespace mutt;
using namespace mutt::papillon;
using namespace mutt::papillon::test;

namespace {

void checkRect(const Rect& actual, const Rect& expected) {
    INFO(actual.x << " " << actual.y << " " << actual.width << " " << actual.height);
    CHECK(actual.x == Approx(expected.x).margin(0.01));
    CHECK(actual.y == Approx(expected.y).margin(0.01));
    CHECK(actual.width == Approx(expected.width).margin(0.01));
    CHECK(actual.height == Approx(expected.height).margin(0.01));
}

}  // namespace

TEST_CASE("every anchor puts an element at the right place in every window shape") {
    struct Window {
        PixelSize size;
        float scale;
        float width;  // of the canvas
    };
    const Window window = GENERATE(Window{{1280, 720}, 1, 1280}, Window{{2560, 1440}, 2, 1280}, Window{{3440, 1440}, 2, 1720});
    struct Along {
        float start;
        float length;
    };
    const auto [horizontal, x] = GENERATE_COPY(std::pair{HorizontalAnchor::Left, Along{20, 200}},
                                               std::pair{HorizontalAnchor::Center, Along{(window.width - 200) / 2 + 20, 200}},
                                               std::pair{HorizontalAnchor::Right, Along{window.width - 220, 200}},
                                               std::pair{HorizontalAnchor::Stretch, Along{5, window.width - 20}});
    const auto [vertical, y] = GENERATE(std::pair{VerticalAnchor::Top, Along{10, 50}},
                                        std::pair{VerticalAnchor::Center, Along{335 - 10, 50}},
                                        std::pair{VerticalAnchor::Bottom, Along{660, 50}},
                                        std::pair{VerticalAnchor::Stretch, Along{7, 720 - 20}});
    Ui ui;
    ui.gpu.setWindowSize(window.size);
    UIRect& rect = ui.element("Element", ui.canvas(), {200, 50}, {20, 10}, horizontal, vertical);
    rect.setMargins({5, 7, 15, 13});

    ui.frame();

    const float s = window.scale;
    checkRect(ui.place(rect), {x.start * s, y.start * s, x.length * s, y.length * s});
}

TEST_CASE("a tall window extends the canvas downwards") {
    Ui ui;
    ui.gpu.setWindowSize({640, 1000});
    UIRect& rect = ui.element("Element", ui.canvas(), {100, 100}, {0, 0}, HorizontalAnchor::Right, VerticalAnchor::Bottom);

    ui.frame();

    checkRect(ui.place(rect), {590, 950, 50, 50});
}

TEST_CASE("the canvas covers only the part of the window inside the bars") {
    Ui ui(R"({"resolution": {"size": [400, 400], "mode": "letterbox"}})");
    Canvas& canvas = ui.canvas();
    canvas.setReferenceSize({200, 200});
    UIRect& rect = ui.element("Element", canvas, {10, 10}, {0, 0}, HorizontalAnchor::Right, VerticalAnchor::Bottom);

    ui.frame();

    checkRect(ui.place(rect), {720 - 36, 720 - 36, 36, 36});
}

TEST_CASE("elements are placed inside their parent, and follow its changes") {
    Ui ui;
    UIRect& panel = ui.element("Panel", ui.canvas(), {400, 200}, {100, 50}, HorizontalAnchor::Left, VerticalAnchor::Top);
    UIRect& label = ui.element("Label", panel, {50, 20}, {10, 5}, HorizontalAnchor::Right, VerticalAnchor::Bottom);
    ui.frame();
    checkRect(ui.place(label), {440, 225, 50, 20});

    panel.setSize({300, 100});
    ui.frame();

    checkRect(ui.place(label), {340, 125, 50, 20});
}

TEST_CASE("rotation and scale turn an element around its centre with everything in it") {
    Ui ui;
    UIRect& panel = ui.element("Panel", ui.canvas(), {200, 100});
    UIRect& label = ui.element("Label", panel, {20, 10}, {0, 0}, HorizontalAnchor::Left);
    panel.gameObject().transform().setRotation(90);
    panel.gameObject().transform().setScale({2, 2});

    ui.frame();

    checkRect(ui.place(panel), {540, 160, 200, 400});
    checkRect(ui.place(label), {630, 520, 20, 40});  // turned counterclockwise, so the left side is at the bottom
}

TEST_CASE("changing the position of an element has no effect") {
    Ui ui;
    UIRect& rect = ui.element("Element", ui.canvas());
    ui.frame();
    const Rect before = ui.place(rect);

    rect.gameObject().transform().setPosition({500, 500});
    ui.frame();

    checkRect(ui.place(rect), before);
}

TEST_CASE("a stack arranges its children") {
    Ui ui;
    const auto direction = GENERATE(StackDirection::Row, StackDirection::Column);
    const auto [distribute, starts] =
        GENERATE(std::pair{StackDistribute::Start, std::array{0.0f, 60.0f, 120.0f}},
                 std::pair{StackDistribute::Center, std::array{65.0f, 125.0f, 185.0f}},
                 std::pair{StackDistribute::End, std::array{130.0f, 190.0f, 250.0f}},
                 std::pair{StackDistribute::Space, std::array{0.0f, 125.0f, 250.0f}});
    const auto [align, across] = GENERATE(std::pair{StackAlign::Start, std::pair{0.0f, 20.0f}},
                                          std::pair{StackAlign::Center, std::pair{40.0f, 20.0f}},
                                          std::pair{StackAlign::End, std::pair{80.0f, 20.0f}},
                                          std::pair{StackAlign::Stretch, std::pair{0.0f, 100.0f}});
    const bool isRow = direction == StackDirection::Row;
    const auto turned = [&](Vec2 v) { return isRow ? v : Vec2{v.y, v.x}; };
    UIRect& rect = ui.element("Stack", ui.canvas(), turned({300, 100}), {0, 0}, HorizontalAnchor::Left, VerticalAnchor::Top);
    UIStack& stack = *rect.gameObject().addComponent<UIStack>();
    stack.setDirection(direction);
    stack.setSpacing(10);
    stack.setDistribute(distribute);
    stack.setAlign(align);
    std::vector<UIRect*> children;
    for (int i = 0; i < 3; ++i) {
        // The offset is ignored.
        children.push_back(&ui.element("Child", rect, turned({50, 20}), {7, 7}));
    }

    ui.frame();

    for (std::size_t i = 0; i < 3; ++i) {
        const Vec2 position = turned({starts[i], across.first});
        const Vec2 size = turned({50, across.second});
        checkRect(ui.place(*children[i]), {position.x, position.y, size.x, size.y});
    }
}

TEST_CASE("a stack keeps its padding, and lets a child stretch across") {
    Ui ui;
    UIRect& rect = ui.element("Stack", ui.canvas(), {200, 300}, {0, 0}, HorizontalAnchor::Left, VerticalAnchor::Top);
    UIStack& stack = *rect.gameObject().addComponent<UIStack>();
    stack.setPadding({10, 20, 30, 40});
    UIRect& child = ui.element("Child", rect, {50, 60}, {}, HorizontalAnchor::Stretch);
    child.setMargins({1, 2, 3, 4});

    ui.frame();

    checkRect(ui.place(child), {11, 20, 156, 60});
}

TEST_CASE("a stack can take the size of its contents, also inside another one") {
    Ui ui;
    UIRect& outer = ui.element("Outer", ui.canvas(), {1, 1}, {0, 0}, HorizontalAnchor::Left, VerticalAnchor::Top);
    outer.gameObject().addComponent<UIStack>()->setFit(true);
    UIRect& inner = ui.element("Inner", outer, {1, 1});
    UIStack& row = *inner.gameObject().addComponent<UIStack>();
    row.setDirection(StackDirection::Row);
    row.setFit(true);
    row.setSpacing(5);
    row.setPadding({1, 2, 3, 4});
    ui.element("A", inner, {50, 20});
    ui.element("B", inner, {70, 40});
    ui.element("C", outer, {30, 100});

    ui.frame();

    checkRect(ui.place(inner), {0, 0, 129, 46});
    checkRect(ui.place(outer), {0, 0, 129, 146});
}

TEST_CASE("inactive children take no space in a stack") {
    Ui ui;
    UIRect& rect = ui.element("Stack", ui.canvas(), {100, 100}, {0, 0}, HorizontalAnchor::Left, VerticalAnchor::Top);
    rect.gameObject().addComponent<UIStack>();
    UIRect& first = ui.element("First", rect, {100, 30});
    UIRect& second = ui.element("Second", rect, {100, 30});
    ui.frame();
    checkRect(ui.place(second), {0, 30, 100, 30});

    first.gameObject().setActive(false);
    ui.frame();

    checkRect(ui.place(second), {0, 0, 100, 30});
    CHECK_FALSE(ui.service().place(first.gameObject().handle()).has_value());
}

TEST_CASE("a stack follows the order of its children") {
    Ui ui;
    UIRect& rect = ui.element("Stack", ui.canvas(), {100, 100}, {0, 0}, HorizontalAnchor::Left, VerticalAnchor::Top);
    rect.gameObject().addComponent<UIStack>();
    ui.element("First", rect, {100, 30});
    UIRect& second = ui.element("Second", rect, {100, 30});
    ui.frame();

    REQUIRE(second.gameObject().setParent(&rect.gameObject(), corgi::Keep::Local, 0).ok());
    ui.frame();

    checkRect(ui.place(second), {0, 0, 100, 30});
}

TEST_CASE("elements in an object without a place of its own are reported") {
    Ui ui;
    Canvas& canvas = ui.canvas();
    GameObject& folder = *ui.world->scene().createObject("Folder");
    REQUIRE(folder.setParent(&canvas.gameObject()).ok());
    UIRect& lost = ui.element("Lost", folder.transform());

    ui.frame(2);

    CHECK_FALSE(ui.service().place(lost.gameObject().handle()).has_value());
    CHECK(ui.log->contains("\"Folder\""));
}

TEST_CASE("text is made smaller until it fits only if it is asked to") {
    Ui ui;
    UIRect& rect = ui.element("Label", ui.canvas(), {120, 30});
    UIText& text = *rect.gameObject().addComponent<UIText>();
    dalmatian::TextFonts& fonts = ui.world->service<dalmatian::RenderingService>()->fonts();
    text.setText("A label that is much too long");
    text.setWrap(GENERATE(true, false));
    ui.frame();
    CHECK(text.usedSize(fonts, rect.size()) == 24.0f);

    text.setOverflow(TextOverflow::Shrink);
    ui.frame();

    const float used = text.usedSize(fonts, rect.size());
    CHECK(used < 24.0f);
    CHECK(used > 4.0f);
    text.setText("Short");
    CHECK(text.usedSize(fonts, rect.size()) == 24.0f);
}

TEST_CASE("a canvas can be shown on its own, even if it is not active, without moving anything") {
    Ui ui;
    Canvas& canvas = ui.canvas();
    UIRect& panel = ui.element("Panel", canvas, {200, 100}, {30, 20}, HorizontalAnchor::Left, VerticalAnchor::Bottom);
    panel.gameObject().addComponent<UIStack>();
    UIRect& button = ui.element("Button", panel, {80, 40});
    UIRect& hidden = ui.element("Hidden", canvas);
    hidden.gameObject().setActive(false);
    canvas.gameObject().setActive(false);

    const auto preview = ui.service().preview(canvas.gameObject().handle(), {2580, 1080});

    REQUIRE(preview.has_value());
    CHECK(preview->size.x == Approx(1720));
    CHECK(preview->size.y == Approx(720));
    REQUIRE(preview->elements.size() == 3);
    const CanvasPreview::Element& shown = preview->elements[1];
    CHECK(shown.object == panel.gameObject().handle());
    CHECK(shown.parent == 0);
    CHECK_FALSE(shown.stacked);
    checkRect(shown.matrix.transformBounds(shown.box()), {-860 + 30, -360 + 20, 200, 100});
    CHECK(preview->elements[2].object == button.gameObject().handle());
    CHECK(preview->elements[2].parent == 1);
    CHECK(preview->elements[2].stacked);
    CHECK(panel.transform().position() == Vec2{});
    CHECK_FALSE(ui.service().preview(panel.gameObject().handle(), {1280, 720}));
}

TEST_CASE("an element that is told to cover a box covers it, for every anchor") {
    const auto horizontal = GENERATE(HorizontalAnchor::Left, HorizontalAnchor::Center, HorizontalAnchor::Right,
                                     HorizontalAnchor::Stretch);
    const auto vertical = GENERATE(VerticalAnchor::Top, VerticalAnchor::Center, VerticalAnchor::Bottom,
                                   VerticalAnchor::Stretch);
    Ui ui;
    Canvas& canvas = ui.canvas();
    UIRect& panel = ui.element("Panel", canvas, {600, 400});
    UIRect& rect = ui.element("Element", panel, {1, 1}, {}, horizontal, vertical);

    const RectPlace place = placeFor(horizontal, vertical, {rect.offset(), rect.size(), rect.margins()}, {600, 400},
                                     {-70, 45}, {120, 30});
    rect.setOffset(place.offset);
    rect.setSize(place.size);
    rect.setMargins(place.margins);

    const auto preview = ui.service().preview(canvas.gameObject().handle(), {1280, 720});
    REQUIRE(preview.has_value());
    const CanvasPreview::Element& shown = preview->elements.back();
    checkRect(shown.matrix.transformBounds(shown.box()), {-70 - 60, 45 - 15, 120, 30});
}
