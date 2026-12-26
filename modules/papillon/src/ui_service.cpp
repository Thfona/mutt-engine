#include "mutt/papillon/ui_service.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "canvas_layout.h"
#include "field_edit.h"
#include "mutt/beagle/log.h"
#include "mutt/corgi/game_object.h"

namespace mutt::papillon {
namespace {

using corgi::Component;
using corgi::GameObject;
using dalmatian::Texture;

constexpr float repeatDelay = 0.4f;
constexpr float repeatInterval = 0.1f;
constexpr const char* directionActions[]{"ui/uiUp", "ui/uiDown", "ui/uiLeft", "ui/uiRight"};

template <class T>
T* find(const corgi::World& world, Handle<Component> handle) {
    return static_cast<T*>(world.find(handle));
}

bool isTrue(const Result<bool>& result) { return result.ok() && *result; }

// A part of an image in one direction, in the element and in the image. It is stretched from one to the other.
struct Slice {
    float start = 0.0f;
    float end = 0.0f;
    float sourceStart = 0.0f;
    float sourceEnd = 0.0f;

    // Keeps the part between two positions.
    Slice within(float low, float high) const {
        const float from = std::clamp(low, start, end);
        const float to = std::clamp(high, start, end);
        const float ratio = end > start ? (sourceEnd - sourceStart) / (end - start) : 0.0f;
        return {from, to, sourceStart + (from - start) * ratio, sourceStart + (to - start) * ratio};
    }
};

// The borders keep their size, unless the element is too small for both.
std::array<Slice, 3> sliced(float length, float source, float nearBorder, float farBorder) {
    nearBorder = std::clamp(nearBorder, 0.0f, source);
    farBorder = std::clamp(farBorder, 0.0f, source - nearBorder);
    const float borders = nearBorder + farBorder;
    const float scale = borders > length ? length / borders : 1.0f;
    const float first = nearBorder * scale;
    const float last = length - farBorder * scale;
    return {{{0.0f, first, 0.0f, nearBorder},
             {first, last, nearBorder, source - farBorder},
             {last, length, source - farBorder, source}}};
}

}  // namespace

UiService::UiService(corgi::World& world, dalmatian::RenderingService& rendering, vizsla::InputService& input)
    : world_(world), rendering_(rendering), input_(input) {
    input_.setFilter(this);
}

UiService::~UiService() {
    // The input service is older, so it is still there.
    input_.setFilter(nullptr);
    endEditing();
    if (white_ != dalmatian::TextureId::None) {
        rendering_.renderer().gpu().destroyTexture(white_);
    }
}

// --- For scripts -------------------------------------------------------------------------------------------------

Result<void> UiService::focus(Handle<GameObject> handle) {
    const GameObject* object = world_.find(handle);
    if (!object || object->isDestroyed()) {
        return Error(ErrorCode::InvalidArgument, "the object to focus does not exist");
    }
    const Component* control = object->getComponent<UIButton>();
    control = control ? control : object->getComponent<UITextField>();
    if (!control) {
        return Error(ErrorCode::InvalidArgument,
                     std::format("\"{}\" cannot be in focus, because it has no UIButton or UITextField",
                                 object->name()));
    }
    const GameObject* canvas = object;
    while (canvas && !canvas->hasComponent<Canvas>()) {
        canvas = canvas->parent();
    }
    if (!canvas) {
        return Error(ErrorCode::InvalidArgument,
                     std::format("\"{}\" cannot be in focus, because it is not inside a Canvas", object->name()));
    }
    requested_ = true;
    focusFromPointer_ = false;
    hovered_ = {};
    if (focused_.object != handle) {
        focused_ = {handle, canvas->handle(), {}};
        accepted_ = {};
        events_.push_back(Focused{control->handle()});
    }
    return {};
}

void UiService::clearFocus() {
    for (const auto& canvas : canvases_) {
        canvas->lastFocus = {};
    }
    focused_ = {};
    hovered_ = {};
    accepted_ = {};
    requested_ = false;
    focusFromPointer_ = false;
}

std::optional<Rect> UiService::place(Handle<GameObject> object) const {
    const auto element = find(object);
    if (!element) {
        return std::nullopt;
    }
    const Rect bounds = boundsOf(*element);
    return Rect{bounds.x, picture_.y - bounds.max().y, bounds.width, bounds.height};
}

// --- Finding elements --------------------------------------------------------------------------------------------

std::optional<UiService::Element> UiService::find(Handle<GameObject> object) const {
    if (object) {
        for (std::size_t c = 0; c < canvases_.size(); ++c) {
            const auto nodes = canvases_[c]->nodes();
            const auto it = std::ranges::find(nodes, object, &CanvasLayout::Node::object);
            if (it != nodes.end() && world_.find(object)) {
                return Element{c, static_cast<std::size_t>(it - nodes.begin())};
            }
        }
    }
    return std::nullopt;
}

const UIControl* UiService::interactive(const CanvasLayout& canvas, std::size_t node) const {
    const auto* control = papillon::find<UIControl>(world_, canvas.nodes()[node].control);
    return control && control->isActive() && control->interactable() ? control : nullptr;
}

bool UiService::listens(const CanvasLayout& layout) const {
    const Canvas* canvas = layout.canvas(world_);
    return canvas && canvas->isActive() && (!world_.frameTime().paused || canvas->gameObject().runsWhilePaused());
}

std::optional<std::size_t> UiService::modal() const {
    for (std::size_t c = canvases_.size(); c-- > 0;) {
        if (listens(*canvases_[c]) && canvases_[c]->canvas(world_)->modal()) {
            return c;
        }
    }
    return std::nullopt;
}

Rect UiService::boundsOf(Element element) const {
    const CanvasLayout::Node& node = canvases_[element.canvas]->nodes()[element.node];
    return node.matrix.transformBounds(node.box());
}

std::optional<UiService::Element> UiService::hit(Vec2 point) const {
    const std::size_t first = firstListening();
    for (std::size_t c = canvases_.size(); c-- > first;) {
        const CanvasLayout& canvas = *canvases_[c];
        if (!listens(canvas)) {
            continue;
        }
        const auto nodes = canvas.nodes();
        for (std::size_t n = nodes.size(); n-- > 0;) {
            const auto* rect = papillon::find<UIRect>(world_, nodes[n].rect);
            const auto* control = papillon::find<UIControl>(world_, nodes[n].control);
            if (!(rect && rect->isActive() && rect->blocksPointer()) && !(control && control->isActive())) {
                continue;
            }
            const auto inverse = nodes[n].matrix.inverse();
            if (inverse && nodes[n].box().contains(inverse->transformPoint(point))) {
                return Element{c, n};
            }
        }
    }
    return std::nullopt;
}

Vec2 UiService::toPicture(Vec2 window) const {
    const Vec2 point = rendering_.lastLayout().toPicture(window);
    return {point.x, picture_.y - point.y};
}

// --- Pointer -----------------------------------------------------------------------------------------------------

Result<void> UiService::setPlayer(vizsla::InputService::Player player) {
    MUTT_TRY(vizsla::InputService::checkPlayer(player));
    player_ = player;
    return {};
}

vizsla::InputService::Player UiService::player() const {
    return player_ && input_.hasDevice(*player_) ? player_ : std::nullopt;
}

vizsla::InputFilter::Decision UiService::decide(const Pointer& actual) {
    const auto user = player();
    // The mouse of another player goes through the UI as if it was not there.
    const bool canPoint = !user || input_.hasKeyboard(*user);
    const Pointer pointer = canPoint ? actual : Pointer{.position = actual.position, .cancelled = true};
    if (!canPoint) {
        hovered_ = {};
    }
    const Vec2 point = toPicture(pointer.position);
    const auto element = canvases_.empty() || !canPoint ? std::nullopt : hit(point);
    const UIControl* control = element ? interactive(*canvases_[element->canvas], element->node) : nullptr;
    const Handle<GameObject> object = control ? control->gameObject().handle() : Handle<GameObject>();

    if (const UITextField* edited = editedField(); edited && (!pointer.pressed || control == edited)) {
        // The focus stays in the field until the player clicks elsewhere.
        const auto place = find(edited->gameObject().handle());
        const bool canPlace = place && edit_->composition.text.empty();
        if (pointer.pressed) {
            edit_->dragging = true;
        }
        if (canPlace && (pointer.pressed || (pointer.moved && edit_->dragging))) {
            edit_->place(offsetAt(*edited, *place, point), !pointer.pressed);
        }
        if (pointer.released || pointer.cancelled) {
            edit_->dragging = false;
        }
    } else if (control && (pointer.moved || pointer.pressed)) {
        if (hovered_ != object) {
            focusFromPointer_ = focusFromPointer_ || !focused_.object;
            setFocus(*element);
            hovered_ = object;
            events_.push_back(Hovered{control->handle()});
        }
    } else if (pointer.moved && !control && hovered_) {
        hovered_ = {};
        if (focusFromPointer_ && !modal()) {
            // Gameplay gets the keys of the UI back.
            clearFocus();
        }
    }
    if (pointer.pressed) {
        pressed_ = object;
        const auto* field = dynamic_cast<const UITextField*>(control);
        if (edit_ && (!field || edit_->field() != field->handle())) {
            endEditing();
        }
        if (field && !edit_) {
            beginEditing(*papillon::find<UITextField>(world_, field->handle()));
            edit_->place(offsetAt(*field, *element, point), false);
            edit_->dragging = true;
        }
    } else if (pointer.released) {
        if (dynamic_cast<const UIButton*>(control) && pressed_ == object) {
            events_.push_back(Clicked{control->handle()});
        }
        pressed_ = {};
    } else if (pointer.cancelled) {
        pressed_ = {};
    }

    const auto focused = find(focused_.object);
    const bool isModal = modal().has_value();
    return {.uiActive = isModal || (focused && listens(*canvases_[focused->canvas])),
            .blockAll = isModal,
            .blockPointer = element.has_value() || pressed_,
            .typing = edit_ != nullptr,
            .uiPlayer = user};
}

// --- Focus -------------------------------------------------------------------------------------------------------

void UiService::setFocus(Element element) {
    CanvasLayout& canvas = *canvases_[element.canvas];
    const Handle<GameObject> object = canvas.nodes()[element.node].object;
    canvas.lastFocus = object;
    const bool changes = focused_.object != object;
    focused_ = {object, canvas.object(), boundsOf(element).center()};
    if (changes) {
        accepted_ = {};
        events_.push_back(Focused{canvas.nodes()[element.node].control});
    }
}

void UiService::focusFirst(std::size_t canvas) {
    for (std::size_t n = 0; n < canvases_[canvas]->nodes().size(); ++n) {
        if (interactive(*canvases_[canvas], n)) {
            setFocus({canvas, n});
            return;
        }
    }
}

void UiService::focusNearest(std::size_t canvas, Vec2 center) {
    std::optional<Element> nearest;
    float shortest = std::numeric_limits<float>::max();
    for (std::size_t n = 0; n < canvases_[canvas]->nodes().size(); ++n) {
        const float distance = length(boundsOf({canvas, n}).center() - center);
        if (distance < shortest && interactive(*canvases_[canvas], n)) {
            shortest = distance;
            nearest = Element{canvas, n};
        }
    }
    if (nearest) {
        setFocus(*nearest);
    } else {
        focused_ = {};
        canvases_[canvas]->lastFocus = {};
    }
}

void UiService::restoreFocus() {
    const std::size_t first = firstListening();
    for (std::size_t c = canvases_.size(); c-- > first;) {
        const auto element = find(canvases_[c]->lastFocus);
        if (element && element->canvas == c && interactive(*canvases_[c], element->node)) {
            setFocus(*element);
            return;
        }
    }
    focused_ = {};
}

void UiService::resolveFocus() {
    const auto top = modal();
    const Handle<GameObject> modalObject = top ? canvases_[*top]->object() : Handle<GameObject>();
    const bool isNewModal = std::exchange(modalObject_, modalObject) != modalObject;
    const std::size_t first = firstListening();

    const auto usable = [&](const std::optional<Element>& element) {
        return element && element->canvas >= first && interactive(*canvases_[element->canvas], element->node);
    };
    const auto current = find(focused_.object);
    std::optional<Element> wanted = usable(current) ? current : std::nullopt;
    if (!std::exchange(requested_, false) || !wanted) {
        for (std::size_t c = first; c < canvases_.size(); ++c) {
            if (canvases_[c]->isNew) {
                const auto element = find(canvases_[c]->canvas(world_)->firstFocus());
                wanted = usable(element) ? element : wanted;
            }
        }
    }
    for (const auto& canvas : canvases_) {
        canvas->isNew = false;
    }

    if (wanted) {
        focusFromPointer_ =
            focusFromPointer_ && current && wanted->canvas == current->canvas && wanted->node == current->node;
        setFocus(*wanted);
    } else if (focused_.object || isNewModal) {
        const auto canvas = std::ranges::find(canvases_, focused_.canvas, [](const auto& c) { return c->object(); });
        const auto index = static_cast<std::size_t>(canvas - canvases_.begin());
        if (focused_.object && canvas != canvases_.end() && index >= first) {
            focusNearest(index, focused_.center);
        } else {
            restoreFocus();
        }
    }
    if (!focused_.object) {
        focusFromPointer_ = false;
    }
}

std::optional<UiService::Element> UiService::neighbour(Element from, int direction) const {
    const CanvasLayout& canvas = *canvases_[from.canvas];
    if (const auto* control = papillon::find<UIControl>(world_, canvas.nodes()[from.node].control)) {
        const Handle<GameObject> links[]{control->up(), control->down(), control->left(), control->right()};
        const auto linked = find(links[direction]);
        if (linked && linked->canvas >= firstListening() && listens(*canvases_[linked->canvas]) &&
            interactive(*canvases_[linked->canvas], linked->node)) {
            return linked;
        }
    }
    // Turned so that the direction is towards positive X.
    const auto turned = [&](const Rect& r) {
        switch (direction) {
            case 0: return Rect{r.y, r.x, r.height, r.width};
            case 1: return Rect{-r.max().y, r.x, r.height, r.width};
            case 2: return Rect{-r.max().x, r.y, r.width, r.height};
            default: return r;
        }
    };
    const Rect start = turned(boundsOf(from));
    std::optional<Element> best;
    float lowest = std::numeric_limits<float>::max();
    for (std::size_t n = 0; n < canvas.nodes().size(); ++n) {
        if (n == from.node || !interactive(canvas, n)) {
            continue;
        }
        const Rect other = turned(boundsOf({from.canvas, n}));
        if (other.x < start.center().x || other.center().x <= start.center().x) {
            continue;  // not mostly that way
        }
        const float along = std::max(other.x - start.max().x, 0.0f);
        const float beside = std::max({other.y - start.max().y, start.y - other.max().y, 0.0f});
        const float offCenter = std::abs(other.center().y - start.center().y);
        const float score = along + 2.0f * beside + 0.1f * offCenter;
        if (score < lowest) {
            lowest = score;
            best = Element{from.canvas, n};
        }
    }
    return best;
}

void UiService::move(int direction) {
    focusFromPointer_ = false;
    hovered_ = {};
    const auto current = find(focused_.object);
    if (!current || current->canvas < firstListening()) {
        if (const auto top = modal()) {
            focusFirst(*top);
        }
        return;
    }
    if (const auto next = neighbour(*current, direction)) {
        setFocus(*next);
    }
}

void UiService::navigate(const corgi::FrameTime& time) {
    for (int direction = 0; direction < 4; ++direction) {
        if (isTrue(input_.wasPressed(directionActions[direction], player()))) {
            move(direction);
            repeating_ = direction;
            untilRepeat_ = repeatDelay;
            return;
        }
    }
    if (!repeating_) {
        return;
    }
    if (!isTrue(input_.isDown(directionActions[*repeating_], player()))) {
        repeating_.reset();
        return;
    }
    untilRepeat_ -= time.unscaledDelta;
    if (untilRepeat_ <= 0.0f) {
        move(*repeating_);
        untilRepeat_ = std::max(untilRepeat_ + repeatInterval, 0.0f);
    }
}

void UiService::update(const corgi::FrameTime& time) {
    navigate(time);
    if (editedField()) {
        edit_->sinceChange += time.unscaledDelta;
        // Keys do not get here, so these come from a gamepad.
        if (isTrue(input_.wasPressed("ui/uiAccept", player()))) {
            edit({vizsla::TextKey::Kind::Enter});
        } else if (isTrue(input_.wasPressed("ui/uiCancel", player()))) {
            edit({vizsla::TextKey::Kind::Escape});
        }
        sendEvents();
        return;
    }
    const auto current = find(focused_.object);
    const bool isUsable = current && current->canvas >= firstListening() && listens(*canvases_[current->canvas]);
    if (isTrue(input_.wasPressed("ui/uiAccept", player())) && isUsable) {
        const UIControl* control = interactive(*canvases_[current->canvas], current->node);
        if (dynamic_cast<const UIButton*>(control)) {
            accepted_ = focused_.object;
            events_.push_back(Clicked{control->handle()});
        } else if (dynamic_cast<const UITextField*>(control)) {
            beginEditing(*papillon::find<UITextField>(world_, control->handle()));
        }
    } else if (!isTrue(input_.isDown("ui/uiAccept", player()))) {
        accepted_ = {};
    }
    if (isTrue(input_.wasPressed("ui/uiCancel", player()))) {
        if (const auto canvas = isUsable ? std::optional(current->canvas) : modal()) {
            events_.push_back(Cancelled{canvases_[*canvas]->canvas(world_)->handle()});
        }
    }
    sendEvents();
}

void UiService::sendEvents() {
    // What handlers cause is sent in the next frame, so that two of them cannot go on forever.
    const auto events = std::exchange(events_, {});
    for (const Event& event : events) {
        std::visit(
            [&]<class T>(const T& e) {
                Component* component = nullptr;
                if constexpr (std::is_same_v<T, Cancelled>) {
                    component = world_.find(e.canvas);
                } else if constexpr (std::is_same_v<T, TextChanged> || std::is_same_v<T, TextSubmitted>) {
                    component = world_.find(e.field);
                } else {
                    component = world_.find(e.button);
                }
                // A handler before this one may have hidden or disabled it.
                if (!component || !component->isActive()) {
                    return;
                }
                if constexpr (std::is_same_v<T, Clicked>) {
                    if (!static_cast<const UIButton*>(component)->interactable()) {
                        return;
                    }
                }
                component->gameObject().events().emit(e);
            },
            event);
    }
}

// --- Text fields -------------------------------------------------------------------------------------------------

void UiService::beginEditing(UITextField& field) {
    const auto stops = [this, handle = field.handle()](const std::string& text) {
        const auto* edited = papillon::find<UITextField>(world_, handle);
        const auto* style = edited ? edited->gameObject().getComponent<UIText>() : nullptr;
        return style ? edited->stopsOf(rendering_.fonts(), *style, text) : std::vector<std::size_t>{0, text.size()};
    };
    edit_ = std::make_unique<FieldEdit>(field.handle(), field.gameObject().handle(), field.text(), stops);
}

void UiService::endEditing() {
    if (edit_) {
        edit_.reset();
        input_.hideTextInput();
    }
}

UITextField* UiService::editedField() {
    if (!edit_) {
        return nullptr;
    }
    const auto element = find(edit_->object());
    auto* field = papillon::find<UITextField>(world_, edit_->field());
    const bool isUsable = field && element && focused_.object == edit_->object() && element->canvas >= firstListening() &&
                          listens(*canvases_[element->canvas]) &&
                          interactive(*canvases_[element->canvas], element->node) == field;
    if (!isUsable) {
        endEditing();
        return nullptr;
    }
    edit_->fit(field->text());
    return field;
}

void UiService::showTextInput(const UITextField::CaretPlace& place) {
    const auto toWindow = [&](Vec2 point) {
        return rendering_.lastLayout().toWindow({point.x, picture_.y - point.y});
    };
    const Vec2 corner = toWindow({place.line.x, place.line.max().y});
    const Vec2 end = toWindow({place.line.max().x, place.line.y});
    const float scale = place.line.width > 0.0f ? (end.x - corner.x) / place.line.width : 1.0f;
    input_.showTextInput({corner.x, corner.y, end.x - corner.x, end.y - corner.y}, place.caret * scale);
}

void UiService::change(UITextField& field, std::optional<std::string> text) {
    if (text && *text != field.text()) {
        field.setText(*text);
        events_.push_back(TextChanged{field.handle()});
    }
}

std::size_t UiService::offsetAt(const UITextField& field, Element element, Vec2 point) const {
    const auto inverse = canvases_[element.canvas]->nodes()[element.node].matrix.inverse();
    return inverse ? field.offsetAt(inverse->transformPoint(point).x) : field.text().size();
}

void UiService::write(const std::string& text) {
    if (UITextField* field = editedField()) {
        edit_->composition = {};
        change(*field, edit_->insert(field->text(), text, field->maxLength()));
    }
}

void UiService::compose(const vizsla::Composition& composition) {
    if (UITextField* field = editedField()) {
        if (!composition.text.empty()) {
            // It takes the place of what is selected.
            change(*field, edit_->erase(field->text()));
        }
        edit_->composition = composition;
        edit_->sinceChange = 0.0f;
    }
}

void UiService::edit(const vizsla::TextKey& key) {
    using Kind = vizsla::TextKey::Kind;
    UITextField* field = editedField();
    // While text is composed, keys belong to the input method.
    if (!field || !edit_->composition.text.empty()) {
        return;
    }
    const std::string text = field->text();
    const auto [first, last] = edit_->selection();
    switch (key.kind) {
        case Kind::Left:
        case Kind::Right:
        case Kind::Home:
        case Kind::End: edit_->move(text, key, field->password()); break;
        case Kind::Backspace:
        case Kind::Delete: change(*field, edit_->erase(text, key, field->password())); break;
        case Kind::SelectAll: edit_->selectAll(text); break;
        case Kind::Copy:
        case Kind::Cut:
            if (first == last || field->password()) {
                break;
            }
            input_.setClipboardText(text.substr(first, last - first));
            if (key.kind == Kind::Cut) {
                change(*field, edit_->erase(text));
            }
            break;
        case Kind::Paste: change(*field, edit_->insert(text, input_.clipboardText(), field->maxLength())); break;
        case Kind::Escape:
            change(*field, edit_->before());
            endEditing();
            break;
        case Kind::Enter:
            events_.push_back(TextSubmitted{field->handle()});
            endEditing();
            break;
    }
}

// --- Drawing -----------------------------------------------------------------------------------------------------

void UiService::arrange() {
    if (structureRevision_ != world_.structureRevision()) {
        structureRevision_ = world_.structureRevision();
        auto previous = std::exchange(canvases_, {});
        world_.each<Canvas>([&](Canvas& canvas) {
            const auto known = std::ranges::find_if(previous, [&](const auto& layout) {
                return layout && layout->object() == canvas.gameObject().handle() && layout->canvas(world_) == &canvas;
            });
            canvases_.push_back(known != previous.end() ? std::move(*known) : std::make_unique<CanvasLayout>(canvas));
            // Most changes are somewhere else, such as a bullet that was fired.
            if (canvases_.back()->isOutdated(world_)) {
                canvases_.back()->rebuild(world_);
            }
        });
    }
    std::ranges::sort(canvases_, {}, [&](const auto& layout) {
        const Canvas* canvas = layout->canvas(world_);
        return std::pair(canvas->order(), canvas->creationIndex());
    });
    for (const auto& canvas : canvases_) {
        canvas->update(world_, picture_);
    }
}

UIButton::State UiService::stateOf(Handle<GameObject> object, const UIControl& control) const {
    if (!control.interactable()) {
        return UIButton::State::Disabled;
    }
    if (object == accepted_ || (object == pressed_ && object == hovered_)) {
        return UIButton::State::Pressed;
    }
    if (object != focused_.object) {
        return UIButton::State::Normal;
    }
    return object == hovered_ ? UIButton::State::Hover : UIButton::State::Focus;
}

void UiService::drawImage(const UIImage& image, const UIButton::Look* look, const Affine2& matrix, Vec2 size,
                          std::uint64_t number) {
    const auto* sprite = &image.sprite();
    if (look && look->sprite.slot()) {
        sprite = &look->sprite;
    }
    const Texture* texture = sprite->get();
    if (sprite->slot() && !texture) {
        return;
    }

    Vec2 source{1, 1};
    Sides border;
    if (texture) {
        source = {static_cast<float>(texture->size().width), static_cast<float>(texture->size().height)};
        border = image.border();
    }
    Vec2 box = size;
    if (texture && image.keepAspect()) {
        box = source * std::min(size.x / source.x, size.y / source.y);
    }
    const FillDirection direction = image.fillDirection();
    Vec2 low;
    Vec2 high = box;
    switch (direction) {
        case FillDirection::Right: high.x = box.x * image.fill(); break;
        case FillDirection::Left: low.x = box.x * (1.0f - image.fill()); break;
        // From the top, like images.
        case FillDirection::Up: low.y = box.y * (1.0f - image.fill()); break;
        case FillDirection::Down: high.y = box.y * image.fill(); break;
    }

    dalmatian::Material material;
    if (texture) {
        material = dalmatian::Material::of(*texture);
    } else {
        material.texture = white_;
    }
    const dalmatian::Material plain = material;
    image.materialChoice().apply(material, rendering_.renderer());
    const dalmatian::SortKey key{.creation = number};
    const dalmatian::SortKey overKey{.creation = number + 1};
    dalmatian::Material overMaterial = plain;
    overMaterial.program = rendering_.renderer().silhouettes();
    const Color over = look ? look->tint : Color{0, 0, 0, 0};

    for (const Slice& row : sliced(box.y, source.y, border.top, border.bottom)) {
        const Slice y = row.within(low.y, high.y);
        for (const Slice& column : sliced(box.x, source.x, border.left, border.right)) {
            const Slice x = column.within(low.x, high.x);
            if (x.end <= x.start || y.end <= y.start) {
                continue;
            }
            const Rect local{x.start - box.x * 0.5f, box.y * 0.5f - y.end, x.end - x.start, y.end - y.start};
            const Rect region{x.sourceStart, y.sourceStart, x.sourceEnd - x.sourceStart, y.sourceEnd - y.sourceStart};
            dalmatian::SpriteInstance instance =
                texture ? dalmatian::makeSprite(matrix, local, region, *texture, image.tint())
                        : dalmatian::SpriteInstance{.xAxis = matrix.xAxis * local.width,
                                                    .yAxis = matrix.yAxis * local.height,
                                                    .position = matrix.transformPoint(local.min()),
                                                    .tint = image.tint().toRgba8()};
            list_.add(key, material, instance);
            if (over.a > 0.0f) {
                Color color = over;
                color.a *= image.tint().a;
                instance.tint = color.toRgba8();
                list_.add(overKey, overMaterial, instance);
            }
        }
    }
}

Result<void> UiService::prepareDrawing() {
    if (white_ == dalmatian::TextureId::None) {
        dalmatian::GpuDevice& gpu = rendering_.renderer().gpu();
        constexpr std::uint32_t pixel = 0xFFFFFFFF;
        MUTT_TRY_ASSIGN(const dalmatian::TextureId texture, gpu.createTexture({.size = {1, 1}}));
        if (const auto filled = gpu.updateTexture(texture, 0, 0, {1, 1}, std::as_bytes(std::span(&pixel, 1))); !filled) {
            gpu.destroyTexture(texture);
            return filled.error();
        }
        white_ = texture;
    }
    list_.clear();
    return {};
}

void UiService::collect(const CanvasLayout& canvas, std::uint64_t& number) {
    for (const CanvasLayout::Node& node : canvas.nodes()) {
        // The image, what is laid over it, and the text, for which a field needs three.
        constexpr std::uint64_t places = 5;
        number += places;
        const auto* control = papillon::find<UIControl>(world_, node.control);
        const auto* button = dynamic_cast<const UIButton*>(control);
        const auto* edited = edit_ && edit_->field() == node.control ? edit_.get() : nullptr;
        if (const auto* image = papillon::find<UIImage>(world_, node.image)) {
            const auto state = control && !edited ? stateOf(node.object, *control) : UIButton::State::Normal;
            const UIButton::Look plain{UIButton::defaultTint(state)};
            drawImage(*image, button ? &button->look(state) : &plain, node.matrix, node.size, number);
        }
        if (auto* text = papillon::find<UIText>(world_, node.text)) {
            if (control && !button) {
                auto& field = *papillon::find<UITextField>(world_, node.control);
                const auto place = field.draw(*text, edited, {.fonts = rendering_.fonts(),
                                                              .list = list_,
                                                              .number = number + 2,
                                                              .matrix = node.matrix,
                                                              .element = node.size,
                                                              .white = white_});
                if (edited) {
                    showTextInput(place);
                }
                continue;
            }
            text->draw(rendering_.fonts(), {.creation = number + 2}, node.matrix, node.size, list_);
        }
    }
}

void UiService::drawElements() {
    const auto draw = [&]() -> Result<void> {
        MUTT_TRY(prepareDrawing());
        std::uint64_t number = 0;
        for (const auto& canvas : canvases_) {
            collect(*canvas, number);
        }
        list_.sort();
        const dalmatian::View view{.position = picture_ * 0.5f, .height = picture_.y};
        return rendering_.renderer().draw(list_, view, *rendering_.picture(), std::nullopt);
    };
    if (const auto drawn = draw(); !drawn) {
        beagle::logger().writeRepeating("papillon.draw", beagle::Severity::Error, "papillon", drawn.error().text());
    }
}

// --- For the editor ------------------------------------------------------------------------------------------------

std::unique_ptr<CanvasLayout> UiService::layoutAlone(Handle<GameObject> object, Vec2 picture, const Affine2& matrix) const {
    const GameObject* found = world_.find(object);
    const Canvas* canvas = found ? found->getComponent<Canvas>() : nullptr;
    if (!canvas || picture.x <= 0.0f || picture.y <= 0.0f) {
        return nullptr;
    }
    auto layout = std::make_unique<CanvasLayout>(*canvas, true);
    layout->rebuild(world_);
    layout->update(world_, picture / CanvasLayout::scaleFor(*canvas, picture), matrix);
    return layout;
}

std::optional<CanvasPreview> UiService::preview(Handle<GameObject> canvas, Vec2 picture) const {
    const auto layout = layoutAlone(canvas, picture, {});
    if (!layout) {
        return std::nullopt;
    }
    CanvasPreview result{.size = layout->nodes().front().size};
    result.elements.reserve(layout->nodes().size());
    for (const CanvasLayout::Node& node : layout->nodes()) {
        const bool stacked = node.parent != CanvasLayout::none && layout->nodes()[node.parent].stack;
        result.elements.push_back({node.object, node.parent, stacked, node.size, node.matrix});
    }
    return result;
}

Result<void> UiService::drawPreview(Handle<GameObject> canvas, Vec2 picture, const dalmatian::View& view,
                                    const dalmatian::RenderTarget& target) {
    // In the pixels of the target, so that text is as sharp as in the game.
    const Vec2 pixels{static_cast<float>(target.size.width), static_cast<float>(target.size.height)};
    const float scale = pixels.y / view.height;
    const auto layout = layoutAlone(canvas, picture, {{scale, 0}, {0, scale}, pixels * 0.5f - view.position * scale});
    if (!layout) {
        return Error(ErrorCode::NotFound, "there is no canvas to draw");
    }
    MUTT_TRY(prepareDrawing());
    std::uint64_t number = 0;
    collect(*layout, number);
    list_.sort();
    return rendering_.renderer().draw(list_, {.position = pixels * 0.5f, .height = pixels.y}, target, std::nullopt);
}

void UiService::draw() {
    const auto size = rendering_.lastLayout().picture;
    if (size.width <= 0 || size.height <= 0) {
        return;
    }
    picture_ = {static_cast<float>(size.width), static_cast<float>(size.height)};
    arrange();
    resolveFocus();
    static_cast<void>(editedField());
    if (rendering_.picture() && !canvases_.empty()) {
        drawElements();
    }
}

}  // namespace mutt::papillon
