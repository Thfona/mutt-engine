#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "imgui_internal.h"
#include "mutt/beagle/log.h"
#include "mutt/boxer/outlines.h"
#include "mutt/dachshund/cells.h"
#include "mutt/dalmatian/camera.h"
#include "mutt/dalmatian/particle_emitter.h"
#include "mutt/dalmatian/rendering_service.h"
#include "mutt/shepherd/object_commands.h"
#include "panels.h"

namespace mutt::shepherd::ui {
namespace {

constexpr float smallestHeight = 0.05f;
constexpr float largestHeight = 100'000.0f;

Glyph glyphFor(IconKind kind) {
    switch (kind) {
        case IconKind::Camera: return Glyph::Camera;
        case IconKind::Collider: return Glyph::Collider;
        case IconKind::Script: return Glyph::Script;
        case IconKind::Empty: break;
    }
    return Glyph::Empty;
}

Rect rectBetween(Vec2 a, Vec2 b) {
    return {std::min(a.x, b.x), std::min(a.y, b.y), std::abs(a.x - b.x), std::abs(a.y - b.y)};
}

// The corners of some cells, from the top left clockwise.
std::array<Vec2, 4> cornersOf(const dachshund::Tilemap& tilemap, const dachshund::CellArea& area) {
    const Vec2 size = tilemap.usedCellSize();
    const Affine2& matrix = tilemap.transform().worldMatrix();
    const auto at = [&](std::int64_t x, std::int64_t y) {
        return matrix.transformPoint({static_cast<float>(x) * size.x, static_cast<float>(y) * size.y});
    };
    const std::int64_t left = area.low.x;
    const std::int64_t right = std::int64_t{area.high.x} + 1;
    const std::int64_t bottom = area.low.y;
    const std::int64_t top = std::int64_t{area.high.y} + 1;
    return {at(left, top), at(right, top), at(right, bottom), at(left, bottom)};
}

// The camera whose bounds can be dragged: the selected one, if it has any. nullptr while a game runs.
const dalmatian::Camera* cameraWithBounds(const Session& session) {
    const std::vector<Id64> selected = session.selection.existing(session.objects());
    if (session.game() || session.painting.on || selected.size() != 1) {
        return nullptr;
    }
    const auto* camera = session.objects().find(selected.front())->getComponent<dalmatian::Camera>();
    return camera && camera->bounds().width > 0.0f && camera->bounds().height > 0.0f ? camera : nullptr;
}

// The distances of the selected object that are shown. Empty while a game runs.
std::vector<Reach> shownReaches(const Session& session) {
    const std::vector<Id64> selected = session.selection.existing(session.objects());
    return session.game() || session.painting.on || selected.size() != 1
               ? std::vector<Reach>() : reachesOf(session.objects(), selected.front());
}

dachshund::Cell cellAt(const dachshund::Tilemap& tilemap, Vec2 position) {
    const auto [x, y] = tilemap.worldToCell(position);
    return {x, y};
}

}  // namespace

ScenePanel::~ScenePanel() {
    if (texture_ != dalmatian::TextureId::None) {
        gpu_.destroyTexture(texture_);
    }
}

Vec2 ScenePanel::toWorld(ImVec2 window) const {
    return view_.toWorld((fromGui(window) - fromGui(origin_)) * pixelsPerPoint_, size_);
}

ImVec2 ScenePanel::toWindow(Vec2 world) const {
    return toGui(fromGui(origin_) + view_.toScreen(world, size_) * (1.0f / pixelsPerPoint_));
}

float ScenePanel::unitsPerPoint() const {
    return view_.height * pixelsPerPoint_ / static_cast<float>(std::max(size_.height, 1));
}

HandleSize ScenePanel::handleSize() const {
    const float unit = ImGui::GetFontSize() * unitsPerPoint();
    return {.length = 5.0f * unit, .square = 0.55f * unit, .tolerance = 0.45f * unit};
}

void ScenePanel::resize(dalmatian::PixelSize size) {
    if (size == size_ && texture_ != dalmatian::TextureId::None) {
        return;
    }
    if (texture_ != dalmatian::TextureId::None) {
        gpu_.destroyTexture(texture_);
        texture_ = dalmatian::TextureId::None;
    }
    size_ = size;
    if (auto created = gpu_.createTexture({.size = size, .target = true})) {
        texture_ = *created;
    } else {
        beagle::logger().writeRepeating("shepherd.scene", beagle::Severity::Error, "shepherd", created.error().text());
    }
}

void ScenePanel::toolbar(Session& session) {
    ProjectState& state = session.state;
    struct Tool {
        const char* label;
        TransformTool tool;
        const char* tooltip;
    };
    for (const Tool& tool : {Tool{"Select", TransformTool::Select, "Select (Q)"},
                             Tool{"Move", TransformTool::Move, "Move (W)"},
                             Tool{"Rotate", TransformTool::Rotate, "Rotate (E)"},
                             Tool{"Scale", TransformTool::Scale, "Scale (R)"}}) {
        const bool on = session.tool == tool.tool && !session.painting.on;
        if (toggle(tool.label, on, tool.tooltip) && !session.isBusy()) {
            session.tool = tool.tool;
            session.painting.on = false;
        }
        ImGui::SameLine(0.0f, 2.0f);
    }
    ImGui::SameLine();
    const bool world = state.axes == HandleAxes::World;
    if (toggle(world ? "World axes###axes" : "Object axes###axes", false,
               "Whether handles follow the world or the object. Scaling always follows the object.")) {
        state.axes = world ? HandleAxes::Object : HandleAxes::World;
    }
    ImGui::SameLine();
    if (toggle("Snap", state.snap.enabled, "Snap to the grid. Hold Ctrl to reverse this for one drag.")) {
        state.snap.enabled = !state.snap.enabled;
    }
    ImGui::SameLine(0.0f, 2.0f);
    if (ImGui::ArrowButton("Snap settings", ImGuiDir_Down)) {
        ImGui::OpenPopup("Snapping");
    }
    if (ImGui::BeginPopup("Snapping")) {
        ImGui::PushItemWidth(ImGui::GetFontSize() * 8.0f);
        constexpr auto flags = ImGuiSliderFlags_AlwaysClamp;
        ImGui::DragFloat("Grid", &state.snap.grid, 0.01f, 0.001f, 1000.0f, "%.3f", flags);
        ImGui::DragFloat("Rotation", &state.snap.rotation, 0.5f, 0.1f, 180.0f, "%.1f deg", flags);
        ImGui::DragFloat("Scale", &state.snap.scale, 0.01f, 0.001f, 100.0f, "%.3f", flags);
        ImGui::DragFloat("UI grid", &state.snap.canvas, 0.5f, 1.0f, 1000.0f, "%.0f", flags);
        ImGui::PopItemWidth();
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Show")) {
        ImGui::OpenPopup("Show");
    }
    if (ImGui::BeginPopup("Show")) {
        ImGui::MenuItem("Grid", nullptr, &state.showGrid);
        ImGui::MenuItem("Icons", nullptr, &state.showIcons);
        ImGui::MenuItem("Collider outlines", nullptr, &state.showColliders);
        ImGui::MenuItem("Lighting", nullptr, &state.showLighting);
        ImGui::EndPopup();
    }
    if (canvas_) {
        canvasToolbar(session);
    } else if (!emitters_.empty()) {
        emitterToolbar(session);
    }
}

// --- Particles ---

void ScenePanel::playEmitters(Session& session) {
    corgi::World& world = session.document().world();
    std::vector<Handle<corgi::Component>> selected;
    if (!session.game() && !canvas_) {
        for (const Id64 id : session.selection.existing(session.objects())) {
            for (const auto* emitter : session.objects().find(id)->getComponents<dalmatian::ParticleEmitter>()) {
                if (emitter->isActive()) {
                    selected.push_back(emitter->handle());
                }
            }
        }
    }
    const auto find = [&](Handle<corgi::Component> handle) {
        return dynamic_cast<dalmatian::ParticleEmitter*>(world.find(handle));
    };
    for (const auto handle : emitters_) {
        dalmatian::ParticleEmitter* emitter = find(handle);
        if (emitter && std::ranges::find(selected, handle) == selected.end()) {
            emitter->stop();
            emitter->clear();
        }
    }
    for (const auto handle : selected) {
        dalmatian::ParticleEmitter* emitter = find(handle);
        if (std::ranges::find(emitters_, handle) == emitters_.end()) {
            emitter->play();
        }
        emitter->advance(ImGui::GetIO().DeltaTime, 1.0f);
    }
    emitters_ = std::move(selected);
}

void ScenePanel::emitterToolbar(Session& session) {
    ImGui::SameLine();
    const bool restart = ImGui::Button("Restart particles");
    ImGui::SameLine(0.0f, 2.0f);
    const bool stop = ImGui::Button("Stop particles");
    if (!restart && !stop) {
        return;
    }
    for (const auto handle : emitters_) {
        if (auto* emitter = dynamic_cast<dalmatian::ParticleEmitter*>(session.document().world().find(handle))) {
            emitter->stop();
            emitter->clear();
            if (restart) {
                emitter->play();
            }
        }
    }
}

// --- Canvases ---

GameSize ScenePanel::canvasShape(const Session& session) const {
    const std::vector<GameSize> shapes = canvasShapes(session.windowShape());
    const auto chosen = std::ranges::find(shapes, canvasShape_, &GameSize::name);
    return chosen == shapes.end() ? shapes.front() : *chosen;
}

void ScenePanel::chooseCanvas(Session& session) {
    const corgi::GameObject* canvas =
        session.painting.on ? nullptr : canvasOf(session.objects(), session.selection);
    const Id64 id = canvas ? canvas->fileId() : Id64{};
    if (!session.drag) {
        canvas_ = canvas ? previewCanvas(session.objects(), id, canvasShape(session)) : std::nullopt;
    } else if (canvas_) {
        // The canvas shows what the drag changes.
        canvas_ = previewCanvas(session.objects(), canvasId_, canvasShape(session));
    }
    if (canvas_ && id && id != canvasId_) {
        canvasId_ = id;
        const float shape = static_cast<float>(size_.width) / static_cast<float>(std::max(size_.height, 1));
        canvasPosition_ = {};
        canvasHeight_ = std::max({canvas_->size.y, canvas_->size.x / shape, 1.0f}) * 1.1f;
    } else if (!canvas_) {
        canvasId_ = {};
    }
}

void ScenePanel::canvasToolbar(Session& session) {
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 11.0f);
    const GameSize chosen = canvasShape(session);
    if (beginCombo("##shape", chosen.name.c_str())) {
        for (const GameSize& shape : canvasShapes(session.windowShape())) {
            if (ImGui::Selectable(shape.name.c_str(), shape.name == chosen.name)) {
                canvasShape_ = shape.name;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("The window that the layout is shown for");
    ImGui::SameLine();
    std::vector<Id64> elements = session.selection.existing(session.objects());
    std::erase_if(elements, [&](Id64 id) {
        const auto* element = elementOf(session.objects(), *canvas_, id);
        return !element || element->parent == papillon::CanvasPreview::none;
    });
    ImGui::BeginDisabled(elements.empty() || !session.canEdit());
    if (ImGui::Button("Anchors")) {
        ImGui::OpenPopup("Anchors");
    }
    ImGui::EndDisabled();
    if (ImGui::BeginPopup("Anchors")) {
        const auto* rect = elements.empty() ? nullptr
                                            : session.objects().find(elements.back())->getComponent<papillon::UIRect>();
        static constexpr std::array columns{"left", "center", "right", "stretch"};
        static constexpr std::array rows{"top", "center", "bottom", "stretch"};
        const float side = ImGui::GetFrameHeight() * 1.3f;
        ImDrawList& list = *ImGui::GetWindowDrawList();
        for (int y = 0; y < 4; ++y) {
            for (int x = 0; x < 4; ++x) {
                const auto horizontal = static_cast<papillon::HorizontalAnchor>(x);
                const auto vertical = static_cast<papillon::VerticalAnchor>(y);
                const std::string name = std::string(rows[static_cast<std::size_t>(y)]) + " " +
                                         columns[static_cast<std::size_t>(x)];
                if (x > 0) {
                    ImGui::SameLine(0.0f, 2.0f);
                }
                const bool on = rect && rect->horizontal() == horizontal && rect->vertical() == vertical;
                if (toggle(("##" + name).c_str(), on, name.c_str(), {side, side}) && !elements.empty()) {
                    session.finishChange();
                    session.notices().check(setAnchors(session.document(), *canvas_, elements, horizontal, vertical));
                }
                // A small picture of an element in its parent.
                const ImVec2 low = ImGui::GetItemRectMin();
                const float edge = side * 0.2f;
                const float room = side - 2.0f * edge;
                const auto along = [&](int anchor) {
                    const float length = anchor == 3 ? room : room * 0.4f;
                    return std::pair{edge + (anchor == 1 ? (room - length) * 0.5f : anchor == 2 ? room - length : 0.0f),
                                     length};
                };
                const auto [left, width] = along(x);
                const auto [top, height] = along(y);
                list.AddRect({low.x + edge * 0.6f, low.y + edge * 0.6f},
                             {low.x + side - edge * 0.6f, low.y + side - edge * 0.6f}, IM_COL32(200, 205, 215, 110));
                list.AddRectFilled({low.x + left, low.y + top}, {low.x + left + width, low.y + top + height},
                                   Colors::active);
            }
        }
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Back to world")) {
        session.finishChange();
        session.selection.clear();
    }
    ImGui::SetItemTooltip("Clears the selection. Selecting something on a canvas shows it again");
}

void ScenePanel::drawCanvasOverlay(Session& session, ImDrawList& list) {
    using Element = papillon::CanvasPreview::Element;
    const SceneObjects& scene = session.objects();
    const auto quad = [&](const Element& element, ImU32 color, float line) {
        const Rect box = element.box();
        const auto at = [&](float x, float y) { return toWindow(element.matrix.transformPoint({x, y})); };
        list.AddQuad(at(box.x, box.y), at(box.max().x, box.y), at(box.max().x, box.max().y), at(box.x, box.max().y), color,
                     line);
    };
    for (std::size_t i = canvas_->elements.size(); i-- > 0;) {
        quad(canvas_->elements[i], i == 0 ? IM_COL32(255, 255, 255, 170) : IM_COL32(200, 205, 215, 50), i == 0 ? 1.5f : 1.0f);
    }
    for (const Id64 id : session.selection.existing(scene)) {
        if (const Element* element = elementOf(scene, *canvas_, id)) {
            quad(*element, Colors::selection, 2.0f);
            for (const AnchorLine& line : anchorLines(scene, *canvas_, id)) {
                list.AddLine(toWindow(line.from), toWindow(line.to), Colors::bounds, 1.5f);
                list.AddCircleFilled(toWindow(line.to), ImGui::GetFontSize() * 0.2f, Colors::bounds);
            }
        }
    }
    if (session.tool != TransformTool::Scale || session.game()) {
        return;
    }
    const auto selected = session.selection.existing(scene);
    const Element* element = selected.empty() ? nullptr : elementOf(scene, *canvas_, selected.back());
    if (!element || element->parent == papillon::CanvasPreview::none) {
        return;
    }
    const auto hovered = session.drag || mouse_ != Mouse::None || !ImGui::IsItemHovered()
                             ? std::nullopt : sideAt(*element, handleSize(), toWorld(ImGui::GetMousePos()));
    const AreaHandle side = hovered.value_or(AreaHandle{});
    const float half = ImGui::GetFontSize() * 0.25f;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            if (x != 0 || y != 0) {
                const ImVec2 at = toWindow(element->matrix.transformPoint(
                    {element->size.x * 0.5f * static_cast<float>(x), element->size.y * 0.5f * static_cast<float>(y)}));
                list.AddRectFilled({at.x - half, at.y - half}, {at.x + half, at.y + half},
                                   hovered && side == AreaHandle{x, y} ? Colors::active : Colors::both);
            }
        }
    }
}

std::vector<Id64> ScenePanel::objectsUnder(const Session& session, ImVec2 position) const {
    if (canvas_) {
        return elementsAt(session.objects(), *canvas_, toWorld(position));
    }
    PickOptions options;
    if (session.state.showIcons) {
        options.iconRadius = ImGui::GetFontSize() * 0.9f * unitsPerPoint();
    }
    return objectsAt(session.objects(), toWorld(position), options);
}

std::unique_ptr<HandleDrag> ScenePanel::grabHandle(Session& session, Vec2 pointer) const {
    // The objects of a running game are only looked at here.
    if (session.game() || session.drag) {
        return nullptr;
    }
    Document& document = session.document();
    const Selection& selection = session.selection;
    if (canvas_ && session.tool == TransformTool::Scale) {
        const auto side = canvasFrame(document, *canvas_, selection, session.tool)
                              ? sideAt(*elementOf(document, *canvas_, selection.existing(document).back()), handleSize(), pointer)
                              : std::nullopt;
        return side ? CanvasDrag::withSide(document, *canvas_, selection, *side, pointer) : nullptr;
    }
    const auto frame = canvas_ ? canvasFrame(document, *canvas_, selection, session.tool)
                               : handleFrame(document, selection, session.tool, session.state.axes);
    const auto handle = frame ? handleAt(*frame, handleSize(), session.tool, pointer) : TransformHandle::None;
    if (handle != TransformHandle::None) {
        if (canvas_) {
            return CanvasDrag::withTool(document, *canvas_, selection, session.tool, handle, pointer);
        }
        return std::make_unique<TransformDrag>(document, selection, session.tool, handle, session.state.axes,
                                               handleSize(), pointer);
    }
    if (const auto* camera = canvas_ ? nullptr : cameraWithBounds(session)) {
        if (const auto side = areaHandleAt(camera->bounds(), handleSize(), pointer)) {
            return std::make_unique<BoundsDrag>(document, *camera, *side, pointer);
        }
    }
    if (!canvas_) {
        const std::vector<Reach> reaches = shownReaches(session);
        if (const Reach* reach = reachAt(reaches, handleSize(), pointer)) {
            return std::make_unique<ReachDrag>(document, *reach);
        }
    }
    return nullptr;
}

void ScenePanel::navigate(Session& session, bool hovered) {
    Vec2& position = viewPosition(session);
    float& height = viewHeight(session);
    const ImGuiIO& io = ImGui::GetIO();
    if (hovered && io.MouseWheel != 0.0f) {
        // The point under the pointer stays where it is.
        const Vec2 before = toWorld(io.MousePos);
        height = std::clamp(height * std::pow(0.85f, io.MouseWheel), smallestHeight, largestHeight);
        view_.height = height;
        position += before - toWorld(io.MousePos);
        view_.position = position;
    }
    if (std::exchange(session.frameSelection, false)) {
        const auto bounds = canvas_ ? boundsOnCanvas(session.objects(), *canvas_, session.selection)
                                    : boundsOf(session.objects(), session.selection.ids());
        if (bounds) {
            const float shape = static_cast<float>(size_.width) / static_cast<float>(std::max(size_.height, 1));
            const float wanted = std::max({bounds->height, bounds->width / shape, 1.0f}) * 1.4f;
            height = std::clamp(wanted, smallestHeight, largestHeight);
            position = bounds->center();
            view_ = {.position = position, .height = height};
        }
    }
}

void ScenePanel::click(Session& session, ImVec2 position) {
    const std::vector<Id64> objects = objectsUnder(session, position);
    Selection& selection = session.selection;
    if (ImGui::GetIO().KeyShift) {
        if (!objects.empty()) {
            selection.toggle(objects.front());
        }
    } else if (objects.empty() && canvas_) {
        selection.set({canvasId_});  // so that the canvas stays
    } else if (objects.empty()) {
        selection.clear();
    } else {
        const bool again = lastClick_ && distance(fromGui(*lastClick_), fromGui(position)) < 5.0f;
        const Id64 current = again && !selection.empty() ? selection.ids().back() : Id64{};
        selection.set({nextUnder(objects, current)});
    }
    lastClick_ = position;
}

void ScenePanel::useMouse(Session& session) {
    const ImGuiIO& io = ImGui::GetIO();
    const SceneObjects& document = session.objects();
    const Vec2 pointer = toWorld(io.MousePos);
    if (ImGui::IsItemActivated()) {
        pressedAt_ = io.MousePos;
        if (ImGui::IsMouseDown(ImGuiMouseButton_Middle) || ImGui::IsKeyDown(ImGuiKey_Space)) {
            mouse_ = Mouse::Pan;
        } else if (session.painting.on) {
            session.finishChange();
            mouse_ = beginStroke(session, pointer) ? Mouse::Paint : Mouse::None;
        } else {
            mouse_ = Mouse::Click;
            session.finishChange();
            if (auto drag = grabHandle(session, pointer)) {
                session.drag = std::move(drag);
                mouse_ = Mouse::Handle;
            }
        }
    }
    if (mouse_ == Mouse::Handle && session.drag) {
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            session.drag->cancel();
            session.drag.reset();
            mouse_ = Mouse::None;
        } else {
            SnapSettings snap = session.state.snap;
            snap.enabled = snap.enabled != io.KeyCtrl;
            // A click on a handle without moving is no change.
            if (io.MousePos.x != pressedAt_.x || io.MousePos.y != pressedAt_.y) {
                session.drag->update(pointer, snap);
            }
        }
    }
    if (mouse_ == Mouse::Paint) {
        if (!session.paintedMap() || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            session.painting.stroke.reset();
        }
        if (!session.painting.stroke) {
            mouse_ = Mouse::None;
        } else if (ImGui::IsItemActive()) {
            session.painting.stroke->moveTo(cellAt(*session.paintedMap(), pointer));
        }
    }
    if (ImGui::IsItemActive()) {
        if (mouse_ == Mouse::Pan) {
            viewPosition(session) += Vec2{-io.MouseDelta.x, io.MouseDelta.y} * unitsPerPoint();
        } else if (mouse_ == Mouse::Click &&
                   distance(fromGui(io.MousePos), fromGui(pressedAt_)) > io.MouseDragThreshold) {
            // Boxes start in an empty area.
            mouse_ = objectsUnder(session, pressedAt_).empty() ? Mouse::Box : Mouse::None;
        }
        return;
    }
    // The button was released.
    const Mouse finished = std::exchange(mouse_, Mouse::None);
    if (finished == Mouse::Handle && session.drag) {
        session.notices().check(session.drag->commit());
        session.drag.reset();
    } else if (finished == Mouse::Paint) {
        finishStroke(session);
    } else if (finished == Mouse::Click) {
        click(session, pressedAt_);
    } else if (finished == Mouse::Box) {
        PickOptions options;
        if (session.state.showIcons) {
            options.iconRadius = 0.0f;
        }
        const Rect area = rectBetween(toWorld(pressedAt_), pointer);
        std::vector<Id64> inside = canvas_ ? elementsIn(document, *canvas_, area) : objectsIn(document, area, options);
        std::ranges::reverse(inside);  // the one in front is the most recent
        if (!io.KeyShift) {
            session.selection.clear();
            if (canvas_ && inside.empty()) {
                session.selection.add(canvasId_);
            }
        }
        for (const Id64 id : inside) {
            session.selection.add(id);
        }
    }
}

bool ScenePanel::beginStroke(Session& session, Vec2 pointer) {
    Session::TilePainting& painting = session.painting;
    const dachshund::Tilemap* tilemap = session.paintedMap();
    if (!tilemap || session.isBusy()) {
        return false;
    }
    const Rect seen = view_.bounds(size_);
    const dachshund::Cell first = cellAt(*tilemap, seen.min());
    auto visible = dachshund::CellArea::between(first, first);
    for (const Vec2 corner : {seen.max(), Vec2{seen.x, seen.max().y}, Vec2{seen.max().x, seen.y}}) {
        const dachshund::Cell cell = cellAt(*tilemap, corner);
        visible = visible.including({cell, cell});
    }
    painting.stroke.emplace(session.document(), painting.layer, painting.tool, painting.block,
                            cellAt(*tilemap, pointer), visible);
    return true;
}

void ScenePanel::finishStroke(Session& session) {
    Session::TilePainting& painting = session.painting;
    if (painting.stroke->tool() != TileTool::Pick) {
        const auto painted = painting.stroke->commit();
        painting.stroke.reset();
        session.notices().check(painted);
        return;
    }
    const dachshund::CellArea area = painting.stroke->area();
    painting.stroke.reset();
    if (area.count() > TileStroke::mostCells) {
        session.notices().warn("The area is too large.");
        return;
    }
    // Nothing is gained by picking an empty area, so the tool stays for another try.
    if (TileBlock block = blockOfMap(*session.paintedMap(), area); !block.isEmpty()) {
        painting.block = std::move(block);
        painting.tool = TileTool::Brush;
    }
}

void ScenePanel::drawPainting(Session& session, const TextureLookup& textures, ImDrawList& list) {
    const dachshund::Tilemap* tilemap = session.paintedMap();
    if (!tilemap || (!ImGui::IsItemHovered() && mouse_ != Mouse::Paint)) {
        return;
    }
    const Session::TilePainting& painting = session.painting;
    const dachshund::Cell cell = cellAt(*tilemap, toWorld(ImGui::GetMousePos()));
    const auto onScreen = [&](const dachshund::CellArea& area) {
        std::array<ImVec2, 4> corners;
        std::ranges::transform(cornersOf(*tilemap, area), corners.begin(), [&](Vec2 at) { return toWindow(at); });
        return corners;
    };
    dachshund::CellArea area{cell, cell};
    if (painting.stroke && (painting.tool == TileTool::Rectangle || painting.tool == TileTool::Pick)) {
        area = painting.stroke->area();
    } else if (painting.tool == TileTool::Brush) {
        const TileBlock& block = painting.block;
        area = dachshund::CellArea::between(cell, {cell.x + block.width - 1, cell.y - block.height + 1});
        // What a click would paint. While the button is held, the map shows it already.
        const dachshund::Tileset* tileset = tilemap->tileset().get();
        if (!painting.stroke && tileset && area.count() <= 1024) {
            for (int row = 0; row < block.height; ++row) {
                for (int column = 0; column < block.width; ++column) {
                    const dachshund::Cell target{area.low.x + column, area.low.y + row};
                    const dachshund::PlacedTile& tile = block.at(column, row);
                    if (const auto place = tileset->placeOf(tile.number)) {
                        const auto& texture = tileset->parts()[place->part].tileset().texture();
                        const ImageFilter filter(list, texture);
                        drawPart(list, textures, texture, tileset->region(tile.number),
                                 orientedCorners(onScreen({target, target}), tile.orientation),
                                 IM_COL32(255, 255, 255, 170));
                    }
                }
            }
        }
    }
    const auto corners = onScreen(area);
    list.AddQuad(corners[0], corners[1], corners[2], corners[3],
                 painting.tool == TileTool::Eraser ? Colors::xAxis : Colors::active, 2.0f);
}

void ScenePanel::drawHandles(Session& session, ImDrawList& list) {
    const auto frame = canvas_ ? canvasFrame(session.objects(), *canvas_, session.selection, session.tool)
                               : handleFrame(session.objects(), session.selection, session.tool, session.state.axes);
    if (!frame || (canvas_ && session.tool == TransformTool::Scale) || session.tool == TransformTool::Select || session.painting.on || session.game()) {
        return;
    }
    const HandleSize size = handleSize();
    const TransformHandle active = session.drag                    ? session.drag->handle()
                                   : mouse_ == Mouse::None && ImGui::IsItemHovered()
                                       ? handleAt(*frame, size, session.tool, toWorld(ImGui::GetMousePos()))
                                       : TransformHandle::None;
    const auto color = [&](TransformHandle handle, ImU32 normal) { return handle == active ? Colors::active : normal; };
    const float unit = ImGui::GetFontSize();
    const float line = unit * 0.14f;
    const ImVec2 center = toWindow(frame->center);
    if (session.tool == TransformTool::Rotate) {
        list.AddCircle(center, size.length / unitsPerPoint(), color(TransformHandle::Ring, Colors::both), 64, line);
        list.AddLine(center, toWindow(frame->center + frame->xAxis * size.length), Colors::xAxis, line * 0.6f);
        return;
    }
    const auto arrow = [&](Vec2 axis, ImU32 tint) {
        const ImVec2 tip = toWindow(frame->center + axis * size.length);
        const Vec2 along = normalized(fromGui(tip) - fromGui(center));
        const Vec2 across{-along.y, along.x};
        list.AddLine(center, tip, tint, line);
        const Vec2 end = fromGui(tip);
        if (session.tool == TransformTool::Move) {
            list.AddTriangleFilled(toGui(end + along * (unit * 0.7f)), toGui(end + across * (unit * 0.32f)),
                                   toGui(end - across * (unit * 0.32f)), tint);
        } else {
            const Vec2 a = along * (unit * 0.28f);
            const Vec2 b = across * (unit * 0.28f);
            list.AddQuadFilled(toGui(end + a + b), toGui(end + a - b), toGui(end - a - b), toGui(end - a + b), tint);
        }
    };
    arrow(frame->xAxis, color(TransformHandle::X, Colors::xAxis));
    arrow(frame->yAxis, color(TransformHandle::Y, Colors::yAxis));
    const Vec2 a = frame->xAxis * size.square;
    const Vec2 b = frame->yAxis * size.square;
    const std::array corners{toWindow(frame->center + a + b), toWindow(frame->center + a - b),
                             toWindow(frame->center - a - b), toWindow(frame->center - a + b)};
    list.AddQuadFilled(corners[0], corners[1], corners[2], corners[3], IM_COL32(240, 200, 60, 70));
    list.AddQuad(corners[0], corners[1], corners[2], corners[3], color(TransformHandle::Both, Colors::both),
                 line * 0.7f);
}

void ScenePanel::drawBounds(const Session& session, ImDrawList& list) {
    const dalmatian::Camera* camera = cameraWithBounds(session);
    if (!camera) {
        return;
    }
    const Rect area = camera->bounds();
    const auto hovered = session.drag || mouse_ != Mouse::None || !ImGui::IsItemHovered()
                             ? std::nullopt
                             : areaHandleAt(area, handleSize(), toWorld(ImGui::GetMousePos()));
    const AreaHandle side = hovered.value_or(AreaHandle{});
    const ImVec2 low = toWindow({area.x, area.max().y});
    const ImVec2 high = toWindow({area.max().x, area.y});
    const float line = ImGui::GetFontSize() * 0.1f;
    list.AddRect(low, high, Colors::bounds, 0.0f, line);
    const auto edge = [&](ImVec2 a, ImVec2 b) { list.AddLine(a, b, Colors::active, line * 2.0f); };
    if (side.x != 0) {
        const float x = side.x < 0 ? low.x : high.x;
        edge({x, low.y}, {x, high.y});
    }
    if (side.y != 0) {
        const float y = side.y > 0 ? low.y : high.y;
        edge({low.x, y}, {high.x, y});
    }
    const ImVec2 center = toWindow(area.center());
    const float half = handleSize().square / unitsPerPoint();
    list.AddRectFilled({center.x - half, center.y - half}, {center.x + half, center.y + half},
                       hovered && side == AreaHandle{} ? Colors::active : Colors::bounds);
}

void ScenePanel::drawReaches(const Session& session, ImDrawList& list) {
    const std::vector<Reach> reaches = shownReaches(session);
    const Reach* hovered = session.drag || mouse_ != Mouse::None || !ImGui::IsItemHovered()
                               ? nullptr : reachAt(reaches, handleSize(), toWorld(ImGui::GetMousePos()));
    const float line = ImGui::GetFontSize() * 0.1f;
    for (const Reach& reach : reaches) {
        const bool active = &reach == hovered;
        list.AddCircle(toWindow(reach.center), reach.radius / unitsPerPoint(), active ? Colors::active : Colors::bounds, 0,
                       active ? line * 2.0f : line);
    }
}

void ScenePanel::drawOverlay(Session& session, ImDrawList& list) {
    if (canvas_) {
        drawCanvasOverlay(session, list);
        drawHandles(session, list);
        drawBox(list);
        return;
    }
    const SceneObjects& document = session.objects();
    const float unit = ImGui::GetFontSize();
    const std::vector<Id64> selected = session.selection.existing(document);

    // What the selected cameras show, in the shape of the game's window.
    for (const Id64 id : selected) {
        const auto* camera = document.find(id)->getComponent<dalmatian::Camera>();
        if (!camera) {
            continue;
        }
        const dalmatian::ScreenLayout layout =
            document.world().service<dalmatian::RenderingService>()->layoutFor(session.windowShape());
        const dalmatian::View view = camera->view(1.0f, layout);
        const dalmatian::PixelSize shape = layout.picture;
        const auto width = static_cast<float>(shape.width);
        const auto height = static_cast<float>(shape.height);
        list.AddQuad(toWindow(view.toWorld({0, 0}, shape)), toWindow(view.toWorld({width, 0}, shape)),
                     toWindow(view.toWorld({width, height}, shape)), toWindow(view.toWorld({0, height}, shape)),
                     IM_COL32(255, 255, 255, 170), 1.5f);
    }
    if (session.state.showIcons) {
        for (const SceneIcon& icon : sceneIcons(document, view_.bounds(size_))) {
            const ImVec2 at = toWindow(icon.position);
            const bool isSelected = session.selection.contains(icon.id);
            list.AddCircleFilled(at, unit * 0.8f, IM_COL32(20, 22, 26, 200));
            list.AddCircle(at, unit * 0.8f, isSelected ? Colors::selection : IM_COL32(200, 205, 215, 160), 0,
                           isSelected ? 2.0f : 1.0f);
            drawGlyph(list, glyphFor(icon.kind), at, unit * 0.55f, IM_COL32(225, 230, 240, 255));
        }
    }
    std::vector<Handle<corgi::GameObject>> handles;
    for (const Id64 id : selected) {
        handles.push_back(document.find(id)->handle());
    }
    auto& rendering = *document.world().service<dalmatian::RenderingService>();
    for (const auto& shapes : rendering.drawnShapes(handles)) {
        if (shapes.size() == 1) {
            list.AddQuad(toWindow(shapes[0][0]), toWindow(shapes[0][1]), toWindow(shapes[0][2]), toWindow(shapes[0][3]),
                         Colors::selection, 2.0f);
        } else if (!shapes.empty()) {
            // A tilemap draws many things, and gets one box.
            Vec2 low = shapes[0][0];
            Vec2 high = low;
            for (const auto& corners : shapes) {
                for (const Vec2 corner : corners) {
                    low = {std::min(low.x, corner.x), std::min(low.y, corner.y)};
                    high = {std::max(high.x, corner.x), std::max(high.y, corner.y)};
                }
            }
            list.AddRect(toWindow({low.x, high.y}), toWindow({high.x, low.y}), Colors::selection, 0.0f, 2.0f);
        }
    }
    drawBounds(session, list);
    drawReaches(session, list);
    drawHandles(session, list);
    drawBox(list);
}

void ScenePanel::drawBox(ImDrawList& list) const {
    if (mouse_ == Mouse::Box) {
        const ImVec2 mouse = ImGui::GetMousePos();
        const ImVec2 low{std::min(pressedAt_.x, mouse.x), std::min(pressedAt_.y, mouse.y)};
        const ImVec2 high{std::max(pressedAt_.x, mouse.x), std::max(pressedAt_.y, mouse.y)};
        list.AddRectFilled(low, high, IM_COL32(255, 160, 40, 40));
        list.AddRect(low, high, Colors::selection);
    }
}

void ScenePanel::draw(Session& session, const TextureLookup& textures) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {4.0f, 4.0f});
    visible_ = ImGui::Begin("Scene", nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    if (visible_) {
        chooseCanvas(session);
        playEmitters(session);
        toolbar(session);
        const ImVec2 area = ImGui::GetContentRegionAvail();
        visible_ = area.x >= 1.0f && area.y >= 1.0f;
        if (visible_) {
            pixelsPerPoint_ = std::max(ImGui::GetIO().DisplayFramebufferScale.x, 0.1f);
            resize({std::max(1, static_cast<int>(area.x * pixelsPerPoint_)),
                    std::max(1, static_cast<int>(area.y * pixelsPerPoint_))});
            origin_ = ImGui::GetCursorScreenPos();
            view_ = {.position = viewPosition(session), .height = viewHeight(session)};
            ImGui::InvisibleButton("View", area, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle);
            if (ImGui::BeginDragDropTarget()) {
                const std::vector<std::string> paths = draggedPaths(ImGui::GetDragDropPayload());
                if (session.canEdit() && !canvas_ && std::ranges::any_of(paths, [&](const std::string& path) {
                        return canBePlaced(session.document(), path);
                    }) && ImGui::AcceptDragDropPayload(draggedAssets)) {
                    session.later([&session, paths, position = toWorld(ImGui::GetMousePos())] {
                        session.selectCreated(placeAssets(session.document(), paths, position));
                    });
                }
                ImGui::EndDragDropTarget();
            }
            navigate(session, ImGui::IsItemHovered() || ImGui::IsItemActive());
            useMouse(session);
            view_.position = viewPosition(session);
            ImDrawList& list = *ImGui::GetWindowDrawList();
            const ImVec2 end{origin_.x + area.x, origin_.y + area.y};
            list.PushClipRect(origin_, end, true);
            if (const ImTextureID image = textures(texture_); image != ImTextureID_Invalid) {
                list.AddImage(ImTextureRef(image), origin_, end);
            }
            drawOverlay(session, list);
            drawPainting(session, textures, list);
            list.PopClipRect();
        }
    }
    // A drag cannot go on in a panel that is hidden.
    if (!visible_ && (session.drag || session.painting.stroke)) {
        session.cancelMouse();
        mouse_ = Mouse::None;
    }
    ImGui::End();
}

Result<void> ScenePanel::drawGrid(dalmatian::Renderer2D& renderer, const dalmatian::RenderTarget& target,
                                  float step) const {
    // Lines that would be too close together are left out.
    step = std::max(step, 1e-3f);
    for (int i = 0; step / unitsPerPoint() < 12.0f; ++i) {
        step *= i % 2 == 0 ? 2.0f : 5.0f;
    }
    const Rect area = view_.bounds(size_);
    std::vector<beagle::DebugDraw::Line> lines;
    const auto colorOf = [](double number) {
        const bool strong = std::fmod(number, 10.0) == 0.0;
        return number == 0.0 ? Color{1, 1, 1, 0.35f} : Color{1, 1, 1, strong ? 0.13f : 0.05f};
    };
    for (double i = std::ceil(area.x / step); i * step <= area.max().x; ++i) {
        const auto x = static_cast<float>(i * step);
        lines.push_back({{x, area.y}, {x, area.max().y}, colorOf(i)});
    }
    for (double i = std::ceil(area.y / step); i * step <= area.max().y; ++i) {
        const auto y = static_cast<float>(i * step);
        lines.push_back({{area.x, y}, {area.max().x, y}, colorOf(i)});
    }
    return renderer.drawLines(lines, view_, target);
}

Result<void> ScenePanel::render(Session& session) {
    if (!visible_ || texture_ == dalmatian::TextureId::None) {
        return {};
    }
    corgi::World& world = session.objects().world();
    auto& rendering = *world.service<dalmatian::RenderingService>();
    dalmatian::Renderer2D& renderer = rendering.renderer();
    const dalmatian::RenderTarget target{texture_, size_, dalmatian::TextureFormat::Rgba8};
    MUTT_TRY(renderer.draw(dalmatian::RenderList(), view_, target, Color{0.18f, 0.19f, 0.22f, 1.0f}));
    if (session.state.showGrid) {
        MUTT_TRY(drawGrid(renderer, target, canvas_ ? session.state.snap.canvas : session.state.snap.grid));
    }
    if (canvas_) {
        const corgi::GameObject* canvas = session.objects().find(canvasId_);
        return canvas ? world.service<papillon::UiService>()->drawPreview(
                            canvas->handle(), pictureFor(session.objects(), canvasShape(session)), view_, target)
                      : Result<void>();
    }
    // A running game shares its world with the Game view, which always shows the lights.
    rendering.setLighting(session.state.showLighting);
    const Result<void> drawn = rendering.draw(view_, target, std::nullopt, 1.0f);
    rendering.setLighting(true);
    MUTT_TRY(drawn);
    if (session.state.showColliders) {
        MUTT_TRY(renderer.drawLines(boxer::colliderOutlines(world), view_, target));
    }
    return {};
}

}  // namespace mutt::shepherd::ui
