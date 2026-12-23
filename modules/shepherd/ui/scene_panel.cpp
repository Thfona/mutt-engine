#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "imgui_internal.h"
#include "mutt/beagle/log.h"
#include "mutt/boxer/outlines.h"
#include "mutt/dachshund/cells.h"
#include "mutt/dalmatian/camera.h"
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
        ImGui::EndPopup();
    }
}

void ScenePanel::navigate(Session& session, bool hovered) {
    ProjectState& state = session.state;
    const ImGuiIO& io = ImGui::GetIO();
    if (hovered && io.MouseWheel != 0.0f) {
        // The point under the pointer stays where it is.
        const Vec2 before = toWorld(io.MousePos);
        state.viewHeight = std::clamp(state.viewHeight * std::pow(0.85f, io.MouseWheel), smallestHeight, largestHeight);
        view_.height = state.viewHeight;
        state.viewPosition += before - toWorld(io.MousePos);
        view_.position = state.viewPosition;
    }
    if (std::exchange(session.frameSelection, false)) {
        const auto bounds = boundsOf(session.objects(), session.selection.ids());
        if (bounds) {
            const float shape = static_cast<float>(size_.width) / static_cast<float>(std::max(size_.height, 1));
            const float height = std::max({bounds->height, bounds->width / shape, 1.0f}) * 1.4f;
            state.viewHeight = std::clamp(height, smallestHeight, largestHeight);
            state.viewPosition = bounds->center();
            view_ = {.position = state.viewPosition, .height = state.viewHeight};
        }
    }
}

void ScenePanel::click(Session& session, ImVec2 position) {
    const float radius = ImGui::GetFontSize() * 0.9f * unitsPerPoint();
    PickOptions options;
    if (session.state.showIcons) {
        options.iconRadius = radius;
    }
    const std::vector<Id64> objects = objectsAt(session.objects(), toWorld(position), options);
    Selection& selection = session.selection;
    if (ImGui::GetIO().KeyShift) {
        if (!objects.empty()) {
            selection.toggle(objects.front());
        }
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
            const auto frame = handleFrame(document, session.selection, session.tool, session.state.axes);
            // The objects of a running game are only looked at here.
            const auto handle = frame && !session.game() ? handleAt(*frame, handleSize(), session.tool, pointer) : TransformHandle::None;
            session.finishChange();
            if (handle != TransformHandle::None && !session.drag) {
                session.drag = std::make_unique<TransformDrag>(session.document(), session.selection, session.tool,
                                                               handle, session.state.axes, handleSize(), pointer);
                mouse_ = Mouse::Handle;
            } else if (const auto* camera = session.drag ? nullptr : cameraWithBounds(session)) {
                if (const auto side = areaHandleAt(camera->bounds(), handleSize(), pointer)) {
                    session.drag = std::make_unique<BoundsDrag>(session.document(), *camera, *side, pointer);
                    mouse_ = Mouse::Handle;
                }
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
            session.state.viewPosition += Vec2{-io.MouseDelta.x, io.MouseDelta.y} * unitsPerPoint();
        } else if (mouse_ == Mouse::Click &&
                   distance(fromGui(io.MousePos), fromGui(pressedAt_)) > io.MouseDragThreshold) {
            PickOptions options;
            if (session.state.showIcons) {
                options.iconRadius = ImGui::GetFontSize() * 0.9f * unitsPerPoint();
            }
            // Boxes start in an empty area.
            mouse_ = objectsAt(document, toWorld(pressedAt_), options).empty() ? Mouse::Box : Mouse::None;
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
        std::vector<Id64> inside = objectsIn(document, rectBetween(toWorld(pressedAt_), pointer), options);
        std::ranges::reverse(inside);  // the one in front is the most recent
        if (!io.KeyShift) {
            session.selection.clear();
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
            const ImageFilter filter(list, tileset->texture());
            for (int row = 0; row < block.height; ++row) {
                for (int column = 0; column < block.width; ++column) {
                    const dachshund::Cell target{area.low.x + column, area.low.y + row};
                    if (const int tile = block.at(column, row); tile != dachshund::Tilemap::empty) {
                        drawPart(list, textures, tileset->texture(), tileset->region(tile), onScreen({target, target}),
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
    const auto frame = handleFrame(session.objects(), session.selection, session.tool, session.state.axes);
    if (!frame || session.tool == TransformTool::Select || session.painting.on || session.game()) {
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

void ScenePanel::drawOverlay(Session& session, ImDrawList& list) {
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
    drawHandles(session, list);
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
        toolbar(session);
        const ImVec2 area = ImGui::GetContentRegionAvail();
        visible_ = area.x >= 1.0f && area.y >= 1.0f;
        if (visible_) {
            pixelsPerPoint_ = std::max(ImGui::GetIO().DisplayFramebufferScale.x, 0.1f);
            resize({std::max(1, static_cast<int>(area.x * pixelsPerPoint_)),
                    std::max(1, static_cast<int>(area.y * pixelsPerPoint_))});
            origin_ = ImGui::GetCursorScreenPos();
            view_ = {.position = session.state.viewPosition, .height = session.state.viewHeight};
            ImGui::InvisibleButton("View", area, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle);
            if (ImGui::BeginDragDropTarget()) {
                const std::vector<std::string> paths = draggedPaths(ImGui::GetDragDropPayload());
                if (session.canEdit() && std::ranges::any_of(paths, [&](const std::string& path) {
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
            view_.position = session.state.viewPosition;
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
        // Lines that would be too close together are left out.
        float step = std::max(session.state.snap.grid, 1e-3f);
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
        MUTT_TRY(renderer.drawLines(lines, view_, target));
    }
    MUTT_TRY(rendering.draw(view_, target, std::nullopt, 1.0f));
    if (session.state.showColliders) {
        MUTT_TRY(renderer.drawLines(boxer::colliderOutlines(world), view_, target));
    }
    return {};
}

}  // namespace mutt::shepherd::ui
