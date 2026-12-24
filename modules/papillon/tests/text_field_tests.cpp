#include <algorithm>

#include "ui_fixture.h"

using namespace mutt;
using namespace mutt::papillon;
using namespace mutt::papillon::test;

using Events = std::vector<std::string>;

namespace {

constexpr Vec2 middle{640, 360};

struct Form {
    Ui ui;
    Canvas& canvas = ui.canvas();
    UITextField& field = add("Name", {});
    UIButton& below = ui.button("OK", canvas, {0, -100});

    Form() { ui.frame(); }

    UITextField& add(const std::string& name, Vec2 offset) {
        GameObject& object = ui.element(name, canvas, {300, 40}, offset).gameObject();
        object.addComponent<UIImage>();
        object.addComponent<UIText>()->setAlign(dalmatian::TextAlign::Left);
        ui.listen(object);
        return *object.addComponent<UITextField>();
    }
    void begin() {
        REQUIRE(ui.service().focus(field.gameObject().handle()).ok());
        ui.frame();
        ui.tap(Key::Enter);
        REQUIRE(isEditing());
        ui.takeEvents();
    }
    bool isEditing() const { return ui.platform.textInput().has_value(); }
    void type(const std::string& text) {
        ui.platform.push(TextInputEvent{text});
        ui.frame();
    }
    void compose(const std::string& text, int start = 0, int length = 0) {
        ui.platform.push(TextCompositionEvent{text, start, length});
        ui.frame();
    }
    void with(Key modifier, Key key) {
        ui.key(modifier, true);
        ui.tap(key);
        ui.key(modifier, false);
    }
    std::size_t count(const std::string& event) {
        const Events events = ui.takeEvents();
        return static_cast<std::size_t>(std::ranges::count(events, event));
    }
};

}  // namespace

TEST_CASE("a field is filled in with the keyboard, and Enter ends it") {
    Form form;
    form.field.setText("Rex");
    form.begin();

    form.type(" the");
    form.type(" dog");
    CHECK(form.field.text() == "Rex the dog");
    CHECK(form.count("Name changed") == 2);
    form.ui.tap(Key::Enter);

    CHECK(form.count("Name submitted") == 1);
    CHECK_FALSE(form.isEditing());
    form.type("x");
    CHECK(form.field.text() == "Rex the dog");
}

TEST_CASE("Escape brings the old text back") {
    Form form;
    form.field.setText("Rex");
    form.begin();
    form.type("y");

    form.ui.tap(Key::Escape);

    CHECK(form.field.text() == "Rex");
    CHECK_FALSE(form.isEditing());
    CHECK(form.ui.takeEvents() == Events{"Name changed", "Name changed"});
}

TEST_CASE("no key reaches the game or the menu while a field is filled in") {
    Form form;
    form.begin();

    for (const auto& [key, action] : {std::pair(Key::Space, "jump"), std::pair(Key::F, "fire"), std::pair(Key::Down, "ui/uiDown")}) {
        form.ui.key(key, true);
        CHECK_FALSE(form.ui.isDown(action));
        form.ui.key(key, false);
    }
    CHECK(form.ui.focused() == "Name");

    // The key that ends it does nothing else, even while it stays down.
    form.ui.key(Key::Escape, true);
    CHECK_FALSE(form.isEditing());
    CHECK_FALSE(form.ui.isDown("pause"));
    form.ui.frame();
    CHECK_FALSE(form.ui.isDown("pause"));
    form.ui.key(Key::Escape, false);
    form.ui.takeEvents();
    form.ui.tap(Key::Down);
    CHECK(form.ui.focused() == "OK");
}

TEST_CASE("the caret moves by visible characters") {
    Form form;
    // An e with a separate accent, and a letter of three bytes.
    form.field.setText("ae\xCC\x81\xE3\x81\x82");
    form.begin();

    form.ui.tap(Key::Left);
    form.type("1");
    CHECK(form.field.text() == "ae\xCC\x81" "1\xE3\x81\x82");
    form.ui.tap(Key::Backspace);
    form.ui.tap(Key::Backspace);
    CHECK(form.field.text() == "a\xE3\x81\x82");
    form.ui.tap(Key::Delete);
    CHECK(form.field.text() == "a");
    form.ui.tap(Key::Home);
    form.type("b");
    CHECK(form.field.text() == "ba");
    form.ui.tap(Key::End);
    form.type("c");
    CHECK(form.field.text() == "bac");
}

TEST_CASE("Ctrl moves and removes whole words") {
    Form form;
    form.field.setText("good old dog");
    form.begin();

    form.with(Key::LeftCtrl, Key::Left);
    form.type("X");
    CHECK(form.field.text() == "good old Xdog");
    form.with(Key::LeftCtrl, Key::Backspace);
    CHECK(form.field.text() == "good old dog");
    form.with(Key::LeftCtrl, Key::Backspace);
    CHECK(form.field.text() == "good dog");
    form.ui.tap(Key::Home);
    form.with(Key::LeftCtrl, Key::Right);
    form.with(Key::LeftCtrl, Key::Delete);
    CHECK(form.field.text() == "good ");
}

TEST_CASE("selected text is replaced, copied, and cut") {
    Form form;
    form.field.setText("one two");
    form.begin();

    form.ui.key(Key::LeftShift, true);
    for (int i = 0; i < 3; ++i) {
        form.ui.tap(Key::Left);
    }
    form.ui.key(Key::LeftShift, false);
    form.with(Key::LeftCtrl, Key::C);
    CHECK(form.ui.platform.clipboardText() == "two");
    form.type("2");
    CHECK(form.field.text() == "one 2");
    form.with(Key::LeftCtrl, Key::A);
    form.with(Key::LeftCtrl, Key::X);
    CHECK(form.field.text().empty());
    CHECK(form.ui.platform.clipboardText() == "one 2");
    REQUIRE(form.ui.platform.setClipboardText("a\r\nb\tc\x01").ok());
    form.with(Key::LeftCtrl, Key::V);
    CHECK(form.field.text() == "a b c");
}

TEST_CASE("shortcuts follow the letters on the player's keyboard") {
    Form form;
    form.field.setText("abc");
    form.ui.platform.setKeyLabel(Key::Q, "a");
    form.ui.platform.setKeyLabel(Key::A, "q");
    form.begin();

    form.with(Key::LeftCtrl, Key::A);
    form.type("d");
    CHECK(form.field.text() == "abcd");
    form.with(Key::LeftCtrl, Key::Q);
    form.type("e");
    CHECK(form.field.text() == "e");
}

TEST_CASE("a field takes only as many visible characters as it may have") {
    Form form;
    form.field.setMaxLength(4);
    form.begin();

    form.type("ae\xCC\x81");
    form.type("bcd");
    CHECK(form.field.text() == "ae\xCC\x81" "bc");
    form.type("x");
    CHECK(form.field.text() == "ae\xCC\x81" "bc");
    form.with(Key::LeftCtrl, Key::A);
    form.type("xyzzy");
    CHECK(form.field.text() == "xyzz");
}

TEST_CASE("a password cannot be copied") {
    Form form;
    form.field.setPassword(true);
    form.field.setText("two words");
    form.begin();
    REQUIRE(form.ui.platform.setClipboardText("before").ok());

    form.with(Key::LeftCtrl, Key::A);
    form.with(Key::LeftCtrl, Key::C);
    form.with(Key::LeftCtrl, Key::X);

    CHECK(form.ui.platform.clipboardText() == "before");
    CHECK(form.field.text() == "two words");
    form.ui.tap(Key::End);
    form.with(Key::LeftCtrl, Key::Left);
    form.type("x");
    CHECK(form.field.text() == "xtwo words");  // where its words are stays secret
}

TEST_CASE("an input method composes a name before it becomes part of the text") {
    Form form;
    form.field.setText("Rex ");
    form.begin();
    const float before = form.ui.platform.textInput()->caret;

    form.compose("\xE3\x81\xAF", 1);  // ha
    CHECK(form.field.text() == "Rex ");
    const float during = form.ui.platform.textInput()->caret;
    CHECK(during > before);
    form.compose("\xE3\x81\xAF\xE3\x81\xA1", 2);  // hachi
    CHECK(form.ui.platform.textInput()->caret > during);
    // The keys that choose a word belong to the input method.
    form.ui.tap(Key::Left);
    form.ui.tap(Key::Enter);
    REQUIRE(form.isEditing());
    form.compose("\xE5\x85\xAB", 0, 1);  // the same in another script
    CHECK(form.field.text() == "Rex ");
    CHECK(form.ui.takeEvents().empty());

    SECTION("confirmed") {
        form.ui.platform.push(TextCompositionEvent{});
        form.type("\xE5\x85\xAB");
        CHECK(form.field.text() == "Rex \xE5\x85\xAB");
        CHECK(form.count("Name changed") == 1);
    }
    SECTION("given up") {
        form.compose("");
        CHECK(form.field.text() == "Rex ");
        CHECK(form.ui.platform.textInput()->caret == Approx(before));
    }
}

TEST_CASE("a pointer places the caret and selects") {
    Form form;
    form.field.setText("wwwwwwww");
    form.ui.frame();
    const Rect place = form.ui.place(form.field);
    const float left = place.x + 1;

    form.ui.moveMouse({left, middle.y});
    form.ui.mouse(true);
    REQUIRE(form.isEditing());
    form.ui.mouse(false);
    form.type("a");
    CHECK(form.field.text() == "awwwwwwww");
    form.ui.mouse(true);
    form.ui.moveMouse({place.max().x - 1, middle.y});
    form.ui.mouse(false);
    form.type("b");
    CHECK(form.field.text() == "b");
    CHECK(form.count("Name clicked") == 0);
}

TEST_CASE("editing ends and keeps the text when something else is used") {
    Form form;
    form.begin();
    form.type("Rex");

    SECTION("another button is clicked") {
        form.ui.moveMouse({640, 460});
        CHECK(form.ui.focused() == "Name");  // moving is not enough
        form.ui.mouse(true);
        form.ui.mouse(false);
        CHECK(form.count("OK clicked") == 1);
    }
    SECTION("the game is clicked") { form.ui.mouse(true); form.ui.moveMouse({10, 10}); form.ui.mouse(false); form.ui.mouse(true); }
    SECTION("a gamepad moves on") {
        form.ui.tap(GamepadButton::DPadDown);
        CHECK(form.ui.focused() == "OK");
    }
    SECTION("a script focuses another one") {
        REQUIRE(form.ui.service().focus(form.below.gameObject().handle()).ok());
        form.ui.frame();
    }
    SECTION("the field is disabled") {
        form.field.setInteractable(false);
        form.ui.frame();
    }
    SECTION("the canvas disappears") {
        form.canvas.gameObject().setActive(false);
        form.ui.frame();
    }
    CHECK_FALSE(form.isEditing());
    CHECK(form.field.text() == "Rex");
}

TEST_CASE("a gamepad begins, confirms, and gives up") {
    Form form;
    REQUIRE(form.ui.service().focus(form.field.gameObject().handle()).ok());
    form.ui.frame();
    form.ui.tap(GamepadButton::South);
    REQUIRE(form.isEditing());
    form.type("Rex");
    form.ui.takeEvents();

    SECTION("confirm") {
        form.ui.tap(GamepadButton::South);
        CHECK(form.ui.takeEvents() == Events{"Name submitted"});
        CHECK(form.field.text() == "Rex");
    }
    SECTION("give up") {
        form.ui.tap(GamepadButton::East);
        CHECK(form.ui.takeEvents() == Events{"Name changed"});
        CHECK(form.field.text().empty());
    }
    CHECK_FALSE(form.isEditing());
}

TEST_CASE("the system knows where the text appears") {
    Form form;
    form.begin();
    const Rect place = form.ui.place(form.field);

    const auto empty = *form.ui.platform.textInput();
    CHECK(place.contains(empty.line.center()));
    CHECK(empty.line.height == Approx(24));
    CHECK(empty.caret == Approx(0).margin(1));
    form.type("Rex");
    const float some = form.ui.platform.textInput()->caret;
    CHECK(some > 10);
    form.type(std::string(200, 'w'));
    // The end stays visible.
    CHECK(form.ui.platform.textInput()->caret == Approx(empty.line.width).margin(1));
    form.ui.tap(Key::Home);
    CHECK(form.ui.platform.textInput()->caret == Approx(0).margin(1));
}

TEST_CASE("a script can change the text while it is edited") {
    Form form;
    form.field.setText("a long text");
    form.begin();

    form.field.setText("ab\ncd");
    form.type("!");

    CHECK(form.field.text() == "ab cd!");
}

TEST_CASE("a localized field shows its placeholder in the language of the player") {
    Form form;
    form.field.gameObject().addComponent<LocalizedText>()->setKey("name");

    form.ui.frame();

    CHECK(form.field.placeholder() == "name");
}
