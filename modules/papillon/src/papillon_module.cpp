#include "mutt/papillon/papillon_module.h"

#include "mutt/basenji/assert.h"
#include "mutt/corgi/game_object.h"
#include "mutt/papillon/ui_service.h"

namespace mutt::papillon {
namespace {

using collie::Attr;
using corgi::Phase;

// Once the state of every device and action is complete.
class ControlSystem final : public corgi::System {
public:
    explicit ControlSystem(UiService& ui) : ui_(ui) {}
    Phase phase() const override { return Phase::Input; }
    int order() const override { return 100; }
    void run(corgi::World&, const corgi::FrameTime& time) override { ui_.update(time); }

private:
    UiService& ui_;
};

// Before anything is drawn, so that a new language is visible in the same frame. Scenes keep the texts that they were
// saved with, so nothing changes while they are edited.
class LocalizeSystem final : public corgi::System {
public:
    explicit LocalizeSystem(TextService& text) : text_(text) {}
    Phase phase() const override { return Phase::Render; }
    int order() const override { return -1000; }
    void run(corgi::World& world, const corgi::FrameTime&) override {
        text_.update();
        if (!world.isEditMode()) {
            world.each<LocalizedText>([&](LocalizedText& localized) { localized.update(text_); });
        }
    }

private:
    TextService& text_;
};

// Between the world and the end of the frame, in Dalmatian.
class DrawSystem final : public corgi::System {
public:
    explicit DrawSystem(UiService& ui) : ui_(ui) {}
    Phase phase() const override { return Phase::Render; }
    int order() const override { return 500; }
    void run(corgi::World&, const corgi::FrameTime&) override { ui_.draw(); }

private:
    UiService& ui_;
};

template <class Event>
void registerButtonEvent(collie::TypeRegistry& registry, const char* name, const char* description,
                         const char* button = "The UIButton or UITextField") {
    registry.event<Event>(name).description(description).property("button", &Event::button, Attr::tooltip(button));
}

template <class Event>
void registerFieldEvent(collie::TypeRegistry& registry, const char* name, const char* description) {
    registry.event<Event>(name).description(description).property("field", &Event::field, Attr::tooltip("The UITextField"));
}

}  // namespace

void PapillonModule::registerTypes(collie::TypeRegistry& registry) {
    using State = UIButton::State;

    registry.enum_<HorizontalAnchor>("HorizontalAnchor")
        .description("The side of its parent that an element of the UI keeps its distance from.")
        .value("left", HorizontalAnchor::Left)
        .value("center", HorizontalAnchor::Center)
        .value("right", HorizontalAnchor::Right)
        .value("stretch", HorizontalAnchor::Stretch);
    registry.enum_<VerticalAnchor>("VerticalAnchor")
        .description("The side of its parent that an element of the UI keeps its distance from.")
        .value("top", VerticalAnchor::Top)
        .value("center", VerticalAnchor::Center)
        .value("bottom", VerticalAnchor::Bottom)
        .value("stretch", VerticalAnchor::Stretch);
    registry.enum_<StackDirection>("StackDirection")
        .description("How a UIStack arranges its children.")
        .value("row", StackDirection::Row)
        .value("column", StackDirection::Column);
    registry.enum_<StackAlign>("StackAlign")
        .description("Where the children of a UIStack are across its direction.")
        .value("start", StackAlign::Start)
        .value("center", StackAlign::Center)
        .value("end", StackAlign::End)
        .value("stretch", StackAlign::Stretch);
    registry.enum_<StackDistribute>("StackDistribute")
        .description("Where the children of a UIStack are along its direction.")
        .value("start", StackDistribute::Start)
        .value("center", StackDistribute::Center)
        .value("end", StackDistribute::End)
        .value("space", StackDistribute::Space);
    registry.enum_<FillDirection>("FillDirection")
        .description("The direction in which a UIImage grows when its fill increases.")
        .value("right", FillDirection::Right)
        .value("left", FillDirection::Left)
        .value("up", FillDirection::Up)
        .value("down", FillDirection::Down);
    registry.enum_<VerticalAlign>("VerticalAlign")
        .description("Where text is in a UIText that is higher than it.")
        .value("top", VerticalAlign::Top)
        .value("middle", VerticalAlign::Middle)
        .value("bottom", VerticalAlign::Bottom);
    registry.enum_<TextOverflow>("TextOverflow")
        .description("What happens to text that is too large for its UIText.")
        .value("show", TextOverflow::Show)
        .value("shrink", TextOverflow::Shrink);

    registry.component<Canvas>("Canvas")
        .category("UI")
        .description("Shows the UI elements below its object on the screen, above the world.")
        .property("referenceSize", &Canvas::referenceSize, &Canvas::setReferenceSize,
                  Attr::tooltip("The size that the layout is designed for, in UI units. All of it is always visible"))
        .property("order", &Canvas::order, &Canvas::setOrder,
                  Attr::tooltip("Higher canvases are drawn on top and receive input first"))
        .property("modal", &Canvas::modal, &Canvas::setModal,
                  Attr::tooltip("Keeps all input from the game and from canvases below"))
        .property("firstFocus", &Canvas::firstFocus, &Canvas::setFirstFocus,
                  Attr::tooltip("The button that is in focus when the canvas appears"));

    registry.component<UIRect>("UIRect")
        .category("UI")
        .description("The place of a UI element in its parent. It sets the position of the object.")
        .property("horizontal", &UIRect::horizontal, &UIRect::setHorizontal,
                  Attr::tooltip("The side of the parent that offset starts from, or stretch"))
        .property("vertical", &UIRect::vertical, &UIRect::setVertical,
                  Attr::tooltip("The side of the parent that offset starts from, or stretch"))
        .property("offset", &UIRect::offset, &UIRect::setOffset,
                  Attr::tooltip("Distance inwards from the sides. For a centred element, to the right and up"))
        .property("size", &UIRect::size, &UIRect::setSize, Attr::min(0),
                  Attr::tooltip("In UI units. Ignored in a direction that stretches"))
        .property("margins", &UIRect::margins, &UIRect::setMargins,
                  Attr::tooltip("Gaps in a direction that stretches: left, top, right, bottom"))
        .property("blocksPointer", &UIRect::blocksPointer, &UIRect::setBlocksPointer,
                  Attr::tooltip("Keeps clicks from what is behind the element, even if it is not a button"));

    registry.component<UIStack>("UIStack")
        .category("UI")
        .requires_<UIRect>()
        .description("Arranges the UI elements directly below its object in a row or a column.")
        .property("direction", &UIStack::direction, &UIStack::setDirection)
        .property("spacing", &UIStack::spacing, &UIStack::setSpacing, Attr::tooltip("Gap between two elements"))
        .property("padding", &UIStack::padding, &UIStack::setPadding,
                  Attr::tooltip("Gaps at the edges: left, top, right, bottom"))
        .property("align", &UIStack::align, &UIStack::setAlign, Attr::tooltip("Across the direction"))
        .property("distribute", &UIStack::distribute, &UIStack::setDistribute,
                  Attr::tooltip("Along the direction. space puts all free room between the elements"))
        .property("fit", &UIStack::fit, &UIStack::setFit, Attr::tooltip("Makes the stack as large as its contents"));

    registry.component<UIImage>("UIImage")
        .category("UI")
        .requires_<UIRect>()
        .description("Draws an image or a plain rectangle in the UI.")
        .property("sprite", &UIImage::sprite, &UIImage::setSprite, Attr::tooltip("A plain rectangle if empty"))
        .property("tint", &UIImage::tint, &UIImage::setTint, Attr::tooltip("The image is multiplied by this colour"))
        .property("border", &UIImage::border, &UIImage::setBorder,
                  Attr::tooltip("Edges that do not stretch, in pixels of the image: left, top, right, bottom"))
        .property("keepAspect", &UIImage::keepAspect, &UIImage::setKeepAspect,
                  Attr::tooltip("Fits the image inside the element without distorting it"))
        .property("fill", &UIImage::fill, &UIImage::setFill, Attr::min(0), Attr::max(1),
                  Attr::tooltip("How much of the image is drawn, for example for a health bar"))
        .property("fillDirection", &UIImage::fillDirection, &UIImage::setFillDirection,
                  Attr::tooltip("The direction in which it grows"))
        .property("material", &UIImage::material, &UIImage::setMaterial,
                  Attr::tooltip("Draws with a shader of the project"))
        .method("setValue",
                [](UIImage& component, const std::string& name, const collie::PlainValue& value) {
                    return component.setValue(name, value.value);
                },
                {"name", "value"},
                "Changes a value of the material for this component only: a number, a Vec2, a Color, or a list of up to "
                "four numbers.")
        .method("clearValues", &UIImage::clearValues, {}, "Goes back to the values of the material.");

    registry.component<UIText>("UIText")
        .category("UI")
        .requires_<UIRect>()
        .description("Draws text in the UI.")
        .property("text", &UIText::text, &UIText::setText, Attr::multiline(), Attr::tooltip("The text to draw"))
        .property("font", &UIText::font, &UIText::setFont, Attr::tooltip("The default font of the project if empty"))
        .property("size", &UIText::size, &UIText::setSize, Attr::min(0.1), Attr::max(10000),
                  Attr::tooltip("Height of a line in UI units"))
        .property("color", &UIText::color, &UIText::setColor)
        .property("align", &UIText::align, &UIText::setAlign)
        .property("verticalAlign", &UIText::verticalAlign, &UIText::setVerticalAlign)
        .property("wrap", &UIText::wrap, &UIText::setWrap, Attr::tooltip("Breaks lines at the width of the element"))
        .property("overflow", &UIText::overflow, &UIText::setOverflow,
                  Attr::tooltip("shrink reduces the size until the text fits"));

    registry.component<UIButton>("UIButton")
        .category("UI")
        .requires_<UIRect>()
        .description("Can be pressed with a pointer, a keyboard, or a gamepad. It sends Clicked to its object, and "
                     "changes how the UIImage there looks.")
        .property("interactable", &UIButton::interactable, &UIButton::setInteractable,
                  Attr::tooltip("Whether it can be pressed now"))
        .property("hoverTint", &UIButton::tint<State::Hover>, &UIButton::setTint<State::Hover>,
                  Attr::tooltip("Laid over the image, as strongly as its opacity, while the pointer is on the button"))
        .property("pressedTint", &UIButton::tint<State::Pressed>, &UIButton::setTint<State::Pressed>,
                  Attr::tooltip("Laid over the image while the button is pressed"))
        .property("disabledTint", &UIButton::tint<State::Disabled>, &UIButton::setTint<State::Disabled>,
                  Attr::tooltip("Laid over the image while the button cannot be pressed"))
        .property("focusTint", &UIButton::tint<State::Focus>, &UIButton::setTint<State::Focus>,
                  Attr::tooltip("Laid over the image while the button is in focus"))
        .property("hoverSprite", &UIButton::sprite<State::Hover>, &UIButton::setSprite<State::Hover>,
                  Attr::tooltip("Replaces the image while the pointer is on the button"))
        .property("pressedSprite", &UIButton::sprite<State::Pressed>, &UIButton::setSprite<State::Pressed>,
                  Attr::tooltip("Replaces the image while the button is pressed"))
        .property("disabledSprite", &UIButton::sprite<State::Disabled>, &UIButton::setSprite<State::Disabled>,
                  Attr::tooltip("Replaces the image while the button cannot be pressed"))
        .property("focusSprite", &UIButton::sprite<State::Focus>, &UIButton::setSprite<State::Focus>,
                  Attr::tooltip("Replaces the image while the button is in focus"))
        .property("up", &UIButton::up, &UIButton::setUp, Attr::tooltip("The next button upwards. The nearest if empty"))
        .property("down", &UIButton::down, &UIButton::setDown,
                  Attr::tooltip("The next button downwards. The nearest if empty"))
        .property("left", &UIButton::left, &UIButton::setLeft,
                  Attr::tooltip("The next button to the left. The nearest if empty"))
        .property("right", &UIButton::right, &UIButton::setRight,
                  Attr::tooltip("The next button to the right. The nearest if empty"));

    registry.component<UITextField>("UITextField")
        .category("UI")
        .requires_<UIText>()
        .description("One line that the player can type into. The UIText on the same object says how it looks. It sends "
                     "TextChanged and TextSubmitted to its object.")
        .property("text", &UITextField::text, &UITextField::setText, Attr::tooltip("What is in the field"))
        .property("placeholder", &UITextField::placeholder, &UITextField::setPlaceholder,
                  Attr::tooltip("Shown faintly while the field is empty"))
        .property("maxLength", &UITextField::maxLength, &UITextField::setMaxLength, Attr::min(0),
                  Attr::tooltip("The most visible characters that the player can type. 0 is no limit"))
        .property("password", &UITextField::password, &UITextField::setPassword,
                  Attr::tooltip("Shows dots, and refuses to copy"))
        .property("interactable", &UITextField::interactable, &UITextField::setInteractable,
                  Attr::tooltip("Whether it can be changed now"))
        .property("caretColor", &UITextField::caretColor, &UITextField::setCaretColor)
        .property("selectionColor", &UITextField::selectionColor, &UITextField::setSelectionColor)
        .property("up", &UITextField::up, &UITextField::setUp,
                  Attr::tooltip("The next element upwards. The nearest if empty"))
        .property("down", &UITextField::down, &UITextField::setDown,
                  Attr::tooltip("The next element downwards. The nearest if empty"))
        .property("left", &UITextField::left, &UITextField::setLeft,
                  Attr::tooltip("The next element to the left. The nearest if empty"))
        .property("right", &UITextField::right, &UITextField::setRight,
                  Attr::tooltip("The next element to the right. The nearest if empty"));

    registry.component<LocalizedText>("LocalizedText")
        .category("UI")
        .description("Shows a text in the language of the player, in the UIText or TextRenderer on the same object.")
        .property("key", &LocalizedText::key, &LocalizedText::setKey,
                  Attr::tooltip("The key of the text in the files of the languages"))
        .method("setValues",
                [](LocalizedText& text, const collie::PlainData& values) { return text.setValues(values.value); },
                {"values"},
                "Sets what is inserted into the text. With { count = 3 }, {count} becomes 3.");

    registerButtonEvent<Clicked>(registry, "Clicked", "Sent to the object of a UIButton when it was pressed.",
                                 "The UIButton");
    registerButtonEvent<Hovered>(registry, "Hovered",
                                 "Sent to the object of a UIButton or UITextField when the pointer moved onto it. "
                                 "Focused is sent as well, unless it was in focus already.");
    registerButtonEvent<Focused>(registry, "Focused",
                                 "Sent to the object of a UIButton or UITextField when it came into focus, in any way.");
    registerFieldEvent<TextChanged>(registry, "TextChanged",
                                    "Sent to the object of a UITextField for each change that the player makes.");
    registerFieldEvent<TextSubmitted>(registry, "TextSubmitted",
                                      "Sent to the object of a UITextField when the player presses Enter in it.");
    registry.event<Cancelled>("Cancelled")
        .description("Sent to the object of a Canvas when the player wants to go back.")
        .property("canvas", &Cancelled::canvas, Attr::tooltip("The Canvas"));

    registry.event<LanguageChanged>("LanguageChanged")
        .description("Sent on the world channel when Text.setLanguage chose another language.")
        .property("language", &LanguageChanged::language, Attr::tooltip("The name of the new language"));
    registry.service<TextService>("Text")
        .description("Texts in the language of the player. The project settings list the languages.")
        .method("get",
                [](TextService& text, const std::string& key, const std::optional<collie::PlainData>& values) {
                    return text.get(key, values ? values->value : collie::Var());
                },
                {"key", "values"},
                "The text for a key. With the values { count = 3 }, {count} in the text becomes 3. If the text is "
                "missing, this is the one of the default language, or else the key.")
        .method("language", &TextService::language, {}, "The name of the current language.")
        .method("setLanguage", &TextService::setLanguage, {"name"},
                "Changes the language of every visible text. It is not saved, so keep it with Save if the player "
                "chose it.")
        .method("languages", &TextService::languages, {}, "The names of all languages, in the order of the project.");

    registry.service<UiService>("UI")
        .description("The focus of menus, for players without a pointer.")
        .method("focus", &UiService::focus, {"object"}, "Puts the UIButton or UITextField of an object in focus.")
        .method("focused", &UiService::focused, {}, "The object that is in focus, or nil.")
        .method("clearFocus", &UiService::clearFocus, {},
                "Takes the focus away, so that all keys work in the game again.")
        .method("setPlayer", &UiService::setPlayer, {"player"},
                "Lets only one player use menus, or everyone without a number. While that player has no device, everyone "
                "can use them.");
}

void PapillonModule::registerLoaders(labrador::AssetManager& assets) {
    assets.addLoader<StringTable>("strings", {".strings"}, std::make_unique<StringTableLoader>());
    assets_ = &assets;
}

Result<void> PapillonModule::configure(const collie::Value& section) {
    MUTT_TRY_ASSIGN(localization_, readLocalizationSettings(section, assets_));
    return {};
}

void PapillonModule::shutdown() {
    localization_ = {};
    assets_ = nullptr;
}

void PapillonModule::addSystems(corgi::World& world) {
    auto* rendering = world.service<dalmatian::RenderingService>();
    auto* input = world.service<vizsla::InputService>();
    MUTT_ASSERT_MSG(rendering && input, "the UI needs the rendering and input modules");
    auto& ui = world.addService<UiService>(world, *rendering, *input);
    world.addSystem<LocalizeSystem>(world.addService<TextService>(world, localization_, preferredLanguages_));
    world.addSystem<ControlSystem>(ui);
    world.addSystem<DrawSystem>(ui);
}

}  // namespace mutt::papillon
