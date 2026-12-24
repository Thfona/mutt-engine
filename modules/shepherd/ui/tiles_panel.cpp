#include <algorithm>
#include <cfloat>
#include <cmath>
#include <format>
#include <iterator>
#include <utility>

#include "panels.h"

namespace mutt::shepherd::ui {
namespace {

using dachshund::Tile;
using dachshund::Tilemap;
using dachshund::Tileset;

constexpr ImU32 solidColor = IM_COL32(90, 200, 255, 90);
constexpr ImU32 solidLine = IM_COL32(90, 200, 255, 255);

struct ToolInfo {
    TileTool tool;
    ImGuiKey key;
    const char* label;
    const char* tooltip;
};
constexpr ToolInfo tools[] = {
    {TileTool::Brush, ImGuiKey_B, "Brush", "Paint the chosen tiles (B)"},
    {TileTool::Eraser, ImGuiKey_D, "Eraser", "Clear cells (D)"},
    {TileTool::Rectangle, ImGuiKey_U, "Rectangle", "Fill a rectangle (U)"},
    {TileTool::Fill, ImGuiKey_G, "Fill", "Replace connected cells with the same tile (G)"},
    {TileTool::Pick, ImGuiKey_I, "Pick", "Take tiles from the map (I)"},
};

}  // namespace

struct TilesPanel::Change {
    ImGuiKey key;
    const char* label;
    const char* tooltip;
    void (TileBlock::*make)();
};

namespace {

// The solid area of a tile in an area of the window.
void drawCollision(ImDrawList& list, const Tileset& tileset, int tile, const ImRect& area) {
    const Tile& data = tileset.tile(tile);
    if (data.oneWay) {
        list.AddRectFilled(area.Min, {area.Max.x, area.Min.y + area.GetHeight() * 0.25f}, solidColor);
        list.AddLine(area.Min, area.GetTR(), solidLine, 1.5f);
    } else if (data.collision == Tile::Collision::Full) {
        list.AddRectFilled(area.Min, area.Max, solidColor);
    } else if (data.collision == Tile::Collision::Polygon) {
        const auto [width, height] = tileset.tileSize();
        std::vector<ImVec2> points;
        for (const Vec2 point : data.polygon) {
            points.push_back({area.Min.x + point.x / static_cast<float>(width) * area.GetWidth(),
                              area.Max.y - point.y / static_cast<float>(height) * area.GetHeight()});
        }
        list.AddConvexPolyFilled(points.data(), static_cast<int>(points.size()), solidColor);
        list.AddPolyline(points.data(), static_cast<int>(points.size()), solidLine, 1.5f, ImDrawFlags_Closed);
    }
}

}  // namespace

const std::array<TilesPanel::Change, 3> TilesPanel::changes{{
    {ImGuiKey_X, "Mirror X", "Mirror the chosen tiles left to right (X)", &TileBlock::mirrorX},
    {ImGuiKey_Y, "Mirror Y", "Mirror the chosen tiles top to bottom (Y)", &TileBlock::mirrorY},
    {ImGuiKey_Z, "Turn", "Turn the chosen tiles to the left (Z)", &TileBlock::turn},
}};

void TilesPanel::show(std::string tileset) {
    tileset_ = std::move(tileset);
    showTileset_ = true;
}

void TilesPanel::keys(Session& session) {
    if (ImGui::GetIO().WantTextInput || session.isBusy() ||
        ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
        return;
    }
    if (ImGui::IsKeyChordPressed(ImGuiKey_Escape)) {
        session.painting.on = false;
    }
    for (const ToolInfo& tool : tools) {
        if (ImGui::IsKeyChordPressed(tool.key) && !layers_.empty()) {
            session.painting.on = true;
            session.painting.tool = tool.tool;
        }
    }
    for (const Change& change : changes) {
        if (ImGui::IsKeyChordPressed(change.key) && session.painting.on) {
            changeBlock(session, change);
        }
    }
}

void TilesPanel::changeBlock(Session& session, const Change& change) {
    Session::TilePainting& painting = session.painting;
    const Tilemap* tilemap = findTilemap(session.document(), painting.layer.object, painting.layer.component);
    const Tileset* tileset = tilemap ? tilemap->tileset().get() : nullptr;
    if (change.make == &TileBlock::turn && tileset && tileset->tileSize().width != tileset->tileSize().height) {
        session.notices().warn("Only square tiles can be turned.");
        return;
    }
    (painting.block.*change.make)();
    painting.on = true;
    if (painting.tool == TileTool::Eraser || painting.tool == TileTool::Pick) {
        painting.tool = TileTool::Brush;
    }
}

void TilesPanel::chooseLayer(Session& session) {
    layers_ = tileLayers(session.document());
    TileLayer& active = session.painting.layer;
    // An object that is selected becomes the active layer.
    if (!std::ranges::equal(session.selection.ids(), lastSelection_)) {
        lastSelection_.assign(session.selection.ids().begin(), session.selection.ids().end());
        const auto layer = std::ranges::find_if(layers_, [&](const TileLayer& one) {
            return !lastSelection_.empty() && one.object == lastSelection_.back();
        });
        if (layer != layers_.end() && !session.painting.stroke) {
            active = *layer;
        }
    }
    const auto current = std::ranges::find(layers_, active.component, &TileLayer::component);
    if (current != layers_.end() && current->object == active.object) {
        active = *current;  // with its new name
    } else {
        active = layers_.empty() ? TileLayer{} : layers_.front();
    }
    // Before a layer is painted, its tileset is probably what the user wants to see.
    const Tilemap* tilemap = findTilemap(session.document(), active.object, active.component);
    const std::string path = tilemap ? tilemap->tileset().path() : std::string();
    if (path != layerTileset_) {
        layerTileset_ = path;
        if (!path.empty() && !showTileset_) {
            tileset_ = path;
        }
    }
}

void TilesPanel::showLayers(Session& session) const {
    const bool painting = session.paintedMap() != nullptr;
    for (const TileLayer& layer : layers_) {
        if (Tilemap* tilemap = findTilemap(session.document(), layer.object, layer.component)) {
            const bool other = painting && layer.component != session.painting.layer.component;
            tilemap->setDimming(!other || others_ == Others::Show ? 1.0f : others_ == Others::Dim ? 0.3f : 0.0f);
        }
    }
}

const Tileset* TilesPanel::load(Session& session) {
    if (tileset_.empty()) {
        return nullptr;
    }
    const auto before = std::exchange(loaded_, session.engine().assets().load<Tileset>(tileset_, "the editor"));
    if (!loaded_ || !loaded_->tileCount()) {
        loadedVersion_ = 0;
        return nullptr;
    }
    if (before != loaded_) {
        drawing_ = false;
        tile_ = 0;
    }
    if (before != loaded_ || loadedVersion_ != loaded_.version()) {
        if (auto data = readTileset(session.document(), tileset_)) {
            data_ = std::move(data).value();
            loadedVersion_ = loaded_.version();
        }
    }
    return loaded_.get();
}

void TilesPanel::tilesetCombo(Session& session) {
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (beginCombo("##tileset", tileset_.empty() ? "Choose a tileset" : tileset_.c_str(), ImGuiComboFlags_HeightLarge)) {
        searchBox(search_);
        for (const labrador::AssetEntry* entry :
             session.engine().assets().entriesOfType(Tileset::assetTypeName)) {
            if (matchesSearch(entry->path, search_) &&
                ImGui::Selectable(entry->path.c_str(), entry->path == tileset_)) {
                tileset_ = entry->path;
            }
        }
        ImGui::EndCombo();
    }
}

int TilesPanel::palette(const char* id, const Tileset& tileset, const TextureLookup& textures, ImVec2 size,
                        const std::function<void(ImDrawList&, int, const ImRect&)>& mark) {
    int hovered = -1;
    ImGui::BeginChild(id, size, ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
    const int columns = std::max(tileset.columns(), 1);
    const int count = *tileset.tileCount();
    const int rows = (count + columns - 1) / columns;
    const auto [width, height] = tileset.tileSize();
    // A small gap shows where a tile ends.
    const ImVec2 cell{std::round(static_cast<float>(width) * zoom_), std::round(static_cast<float>(height) * zoom_)};
    const ImVec2 step{cell.x + 1.0f, cell.y + 1.0f};
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("Palette", {step.x * static_cast<float>(columns), step.y * static_cast<float>(rows)});
    const ImVec2 mouse = ImGui::GetMousePos();
    if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
        const int column = std::clamp(static_cast<int>(std::floor((mouse.x - origin.x) / step.x)), 0, columns - 1);
        const int row = std::clamp(static_cast<int>(std::floor((mouse.y - origin.y) / step.y)), 0, rows - 1);
        hovered = std::min(row * columns + column, count - 1);
    }
    ImDrawList& list = *ImGui::GetWindowDrawList();
    const ImRect clip = ImGui::GetCurrentWindow()->ClipRect;
    const int firstRow = std::clamp(static_cast<int>((clip.Min.y - origin.y) / step.y), 0, rows);
    const int lastRow = std::clamp(static_cast<int>((clip.Max.y - origin.y) / step.y) + 1, 0, rows);
    const ImageFilter filter(list, tileset.texture());
    for (int tile = firstRow * columns; tile < std::min(lastRow * columns, count); ++tile) {
        const ImVec2 low{origin.x + static_cast<float>(tile % columns) * step.x,
                         origin.y + static_cast<float>(tile / columns) * step.y};
        const ImRect area(low, {low.x + cell.x, low.y + cell.y});
        drawPart(list, textures, tileset.texture(), tileset.region(tile),
                 {area.Min, area.GetTR(), area.Max, area.GetBL()});
        mark(list, tile, area);
    }
    ImGui::EndChild();
    return hovered;
}

const Tileset::Part& TilesPanel::choosePart(const Tileset& tileset) {
    const auto parts = tileset.parts();
    part_ = std::min(part_, parts.size() - 1);
    if (parts.size() > 1) {
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (beginCombo("##part", parts[part_].loaded.path().c_str())) {
            for (std::size_t i = 0; i < parts.size(); ++i) {
                if (ImGui::Selectable(parts[i].loaded.path().c_str(), i == part_)) {
                    part_ = i;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("The tileset of this layer is made of several");
    }
    return parts[part_];
}

void TilesPanel::paintPage(Session& session, const TextureLookup& textures) {
    Session::TilePainting& painting = session.painting;
    if (layers_.empty()) {
        ImGui::TextWrapped("The scene has no tilemap. Choose a tileset to begin one.");
        tilesetCombo(session);
        ImGui::BeginDisabled(tileset_.empty() || !session.canEdit());
        if (ImGui::Button("Create tilemap")) {
            session.later([this, &session] {
                if (const auto layer = addTilemap(session.document(), tileset_, Vec2())) {
                    session.painting.layer = *layer;
                    session.painting.on = true;
                    session.painting.tool = TileTool::Brush;
                } else {
                    session.notices().warn(layer.error().text());
                }
            });
        }
        ImGui::EndDisabled();
        return;
    }
    ImGui::BeginDisabled(!session.canEdit());
    ImGui::SetNextItemWidth(-(ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x));
    if (beginCombo("##layer", painting.layer.name.c_str())) {
        for (const TileLayer& layer : layers_) {
            ImGui::PushID(layer.component.toString().c_str());
            if (ImGui::Selectable(layer.name.c_str(), layer == painting.layer)) {
                painting.layer = layer;
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("The layer that is painted");
    ImGui::SameLine();
    if (ImGui::Button("+##layer", {ImGui::GetFrameHeight(), 0})) {
        session.later([&session] {
            if (const auto layer = addTileLayer(session.document(), session.painting.layer)) {
                session.painting.layer = *layer;
            } else {
                session.notices().warn(layer.error().text());
            }
        });
    }
    ImGui::SetItemTooltip("Add a layer above this one");
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Other layers");
    for (const auto& [label, others] : {std::pair{"Show", Others::Show}, std::pair{"Dim", Others::Dim},
                                        std::pair{"Hide", Others::Hide}}) {
        ImGui::SameLine();
        if (ImGui::RadioButton(label, others_ == others)) {
            others_ = others;
        }
    }
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    for (const ToolInfo& tool : tools) {
        if (toggle(tool.label, painting.on && painting.tool == tool.tool, tool.tooltip)) {
            painting.tool = tool.tool;
            painting.on = true;
        }
        // The next one goes into another line if the panel is narrow.
        const ToolInfo* next = &tool + 1;
        if (next != std::end(tools)) {
            const float width = ImGui::CalcTextSize(next->label).x + 2.0f * ImGui::GetStyle().FramePadding.x;
            if (ImGui::GetItemRectMax().x + 2.0f + width < right) {
                ImGui::SameLine(0.0f, 2.0f);
            }
        }
    }
    const Tilemap* tilemap = findTilemap(session.document(), painting.layer.object, painting.layer.component);
    const Tileset* tileset = tilemap ? tilemap->tileset().get() : nullptr;
    if (!tileset || !tileset->tileCount()) {
        ImGui::TextWrapped("This layer has no tileset that can be shown. Choose one in the Inspector.");
    } else {
        for (const Change& change : changes) {
            if (ImGui::Button(change.label)) {
                changeBlock(session, change);
            }
            ImGui::SetItemTooltip("%s", change.tooltip);
            if (&change != &changes.back()) {
                ImGui::SameLine(0.0f, 2.0f);
            }
        }
        const Tileset::Part& part = choosePart(*tileset);
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::SliderFloat("##zoom", &zoom_, 0.5f, 8.0f, "Zoom %.1f", ImGuiSliderFlags_Logarithmic);
        const int columns = std::max(part.tileset().columns(), 1);
        const int tile = palette("Tiles", part.tileset(), textures, {0, 0}, [&](ImDrawList& list, int number, const ImRect& area) {
            const auto& chosen = painting.block.tiles;
            if (painting.on && std::ranges::find(chosen, part.first + number, &dachshund::PlacedTile::number) != chosen.end()) {
                list.AddRect(area.Min, area.Max, Colors::selection, 0.0f, 2.0f);
            }
        });
        if (tile >= 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            pressed_ = tile;
            painting.on = true;
            // These tools do not use the chosen tiles.
            if (painting.tool == TileTool::Eraser || painting.tool == TileTool::Pick) {
                painting.tool = TileTool::Brush;
            }
        }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            pressed_ = -1;
        } else if (pressed_ >= 0 && tile >= 0) {
            painting.block = blockOfPalette(pressed_, tile, columns, part.first);
            // The last row of an image can be shorter.
            for (dachshund::PlacedTile& placed : painting.block.tiles) {
                placed = tileset->contains(placed.number) ? placed : dachshund::PlacedTile();
            }
        }
    }
    ImGui::EndDisabled();
}

void TilesPanel::setCollision(Session& session, std::vector<int> tiles, Tile collision) const {
    session.later([&session, path = tileset_, tiles = std::move(tiles), collision = std::move(collision)] {
        session.notices().check(shepherd::setCollision(session.document(), path, tiles, collision));
    });
}

void TilesPanel::sizes(Session& session) {
    // A number counts once the user leaves the field, because each change is an undo step.
    static_assert(sizeof(dalmatian::PixelSize) == 2 * sizeof(int));
    TilesetData data = data_;
    int size[2] = {data.tileSize.width, data.tileSize.height};
    bool done = false;
    ImGui::PushItemWidth(ImGui::GetFontSize() * 7.0f);
    ImGui::InputInt2("Tile size", size);
    done |= ImGui::IsItemDeactivatedAfterEdit();
    ImGui::InputInt("Margin", &data.margin);
    ImGui::SetItemTooltip("Pixels around the tiles");
    done |= ImGui::IsItemDeactivatedAfterEdit();
    ImGui::InputInt("Spacing", &data.spacing);
    ImGui::SetItemTooltip("Pixels between the tiles");
    done |= ImGui::IsItemDeactivatedAfterEdit();
    ImGui::PopItemWidth();
    data.tileSize = {size[0], size[1]};
    data_ = data;
    if (done) {
        loadedVersion_ = 0;  // back to what the file has, if the numbers are refused
        session.later([&session, path = tileset_, data] {
            session.notices().check(changeTileset(session.document(), path, "Change Tileset", data));
        });
    }
}

void TilesPanel::drawTile(Session& session, const TextureLookup& textures) {
    const Tileset& tileset = *loaded_;
    tile_ = std::clamp(tile_, 0, std::max(*tileset.tileCount() - 1, 0));
    const Tile& data = tileset.tile(tile_);
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Tile %d", tile_);
    ImGui::SameLine();
    const Tile::Collision shown = drawing_ ? Tile::Collision::Polygon : data.collision;
    const bool oneWay = data.oneWay && !drawing_;
    if (ImGui::RadioButton("Empty", shown == Tile::Collision::None && !oneWay)) {
        drawing_ = false;
        setCollision(session, {tile_}, {});
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("Solid", shown == Tile::Collision::Full && !oneWay)) {
        drawing_ = false;
        setCollision(session, {tile_}, {.collision = Tile::Collision::Full});
    }
    ImGui::SameLine();
    const bool isShape = shown == Tile::Collision::Polygon && !oneWay;
    if (ImGui::RadioButton("Shape", isShape) && !isShape) {
        drawing_ = true;
        points_.clear();
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("One-way", oneWay)) {
        drawing_ = false;
        setCollision(session, {tile_}, {.oneWay = true});
    }
    ImGui::SetItemTooltip("Blocks only what lands on its top");
    if (!drawing_ && !corner_) {
        points_ = data.collision == Tile::Collision::Polygon ? data.polygon : std::vector<Vec2>{};
    }

    const float tileWidth = static_cast<float>(tileset.tileSize().width);
    const float tileHeight = static_cast<float>(tileset.tileSize().height);
    const float side = std::min(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 13.0f);
    const float scale = side / std::max(tileWidth, tileHeight);
    const ImVec2 low = ImGui::GetCursorScreenPos();
    const ImRect area(low, {low.x + tileWidth * scale, low.y + tileHeight * scale});
    ImGui::InvisibleButton("Shape of the tile", area.GetSize(),
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    const auto toGuiPoint = [&](Vec2 point) {
        return ImVec2{area.Min.x + point.x * scale, area.Max.y - point.y * scale};
    };
    const ImVec2 mouse = ImGui::GetMousePos();
    const Vec2 pointer{std::clamp(std::round((mouse.x - area.Min.x) / scale), 0.0f, tileWidth),
                       std::clamp(std::round((area.Max.y - mouse.y) / scale), 0.0f, tileHeight)};
    std::optional<std::size_t> near;
    for (std::size_t i = 0; i < points_.size(); ++i) {
        const float reach = ImGui::GetFontSize() * 0.6f;
        if (distance(fromGui(toGuiPoint(points_[i])), fromGui(mouse)) < reach) {
            near = i;
        }
    }
    // Saves a shape that has enough corners.
    const auto finish = [&] {
        const auto shape = collisionShape(points_);
        if (!shape) {
            session.notices().warn("A shape can have at most eight corners, and no dents.");
            points_ = data.polygon;
        } else if (shape->size() >= 3) {
            drawing_ = false;
            setCollision(session, {tile_}, {Tile::Collision::Polygon, *shape});
        } else {
            drawing_ = true;
        }
    };
    if (isShape && ImGui::IsItemActivated()) {
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
            if (near) {
                points_.erase(points_.begin() + static_cast<std::ptrdiff_t>(*near));
                finish();
            }
        } else if (near) {
            corner_ = near;
        } else {
            points_.push_back(pointer);
            corner_ = points_.size() - 1;
        }
    }
    if (corner_ && *corner_ < points_.size()) {
        points_[*corner_] = pointer;
    }
    if (corner_ && !ImGui::IsItemActive()) {
        corner_.reset();
        finish();
    }

    ImDrawList& list = *ImGui::GetWindowDrawList();
    {
        const ImageFilter filter(list, tileset.texture());
        drawPart(list, textures, tileset.texture(), tileset.region(tile_),
                 {area.Min, area.GetTR(), area.Max, area.GetBL()});
    }
    list.AddRect(area.Min, area.Max, ImGui::GetColorU32(ImGuiCol_Border));
    if (!isShape) {
        drawCollision(list, tileset, tile_, area);
        return;
    }
    if (const auto shape = collisionShape(points_); shape && shape->size() >= 3) {
        std::vector<ImVec2> corners;
        std::ranges::transform(*shape, std::back_inserter(corners), toGuiPoint);
        list.AddConvexPolyFilled(corners.data(), static_cast<int>(corners.size()), solidColor);
        list.AddPolyline(corners.data(), static_cast<int>(corners.size()), solidLine, 1.5f, ImDrawFlags_Closed);
    }
    for (std::size_t i = 0; i < points_.size(); ++i) {
        const bool active = corner_ ? corner_ == i : near == i && ImGui::IsItemHovered();
        list.AddCircleFilled(toGuiPoint(points_[i]), ImGui::GetFontSize() * 0.3f, active ? Colors::active : solidLine);
    }
    ImGui::TextWrapped("Click to add a corner, and drag to move one. A right click removes it.");
}

void TilesPanel::tilesetPage(Session& session, const TextureLookup& textures) {
    tilesetCombo(session);
    const Tileset* tileset = load(session);
    if (!tileset) {
        ImGui::TextWrapped("%s", tileset_.empty() ? "Create tilesets in the Assets panel."
                                                  : "This tileset or its image could not be loaded.");
        return;
    }
    if (tileset->isCombined()) {
        ImGui::TextWrapped("This tileset is made of others, which have the images and the collision:");
        for (const Tileset::Part& part : tileset->parts()) {
            if (ImGui::Selectable(part.loaded.path().c_str())) {
                show(part.loaded.path());
            }
        }
        return;
    }
    sizes(session);
    ImGui::SeparatorText("Collision");
    ImGui::TextWrapped("Click tiles to make them solid or not.");
    const float bottom = ImGui::GetFontSize() * 19.0f;
    const float height = std::max(ImGui::GetContentRegionAvail().y - bottom, ImGui::GetFontSize() * 8.0f);
    const int tile = palette("Collision", *tileset, textures, {0, height},
                             [&](ImDrawList& list, int number, const ImRect& area) {
        if (std::ranges::find(marked_, number) != marked_.end()) {
            if (markSolid_) {
                list.AddRectFilled(area.Min, area.Max, solidColor);
            }
        } else {
            drawCollision(list, *tileset, number, area);
        }
        if (number == tile_) {
            list.AddRect(area.Min, area.Max, Colors::selection, 0.0f, 2.0f);
        }
    });
    const auto isPolygon = [&](int number) {
        const Tile& data = tileset->tile(number);
        return data.collision == Tile::Collision::Polygon && !data.oneWay;
    };
    if (tile >= 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !session.isBusy()) {
        tile_ = tile;
        drawing_ = false;
        // A shape took work, so a click only selects it.
        if (!isPolygon(tile)) {
            markSolid_ = tileset->tile(tile).collision == Tile::Collision::None && !tileset->tile(tile).oneWay;
            marked_ = {tile};
        }
    }
    if (!marked_.empty()) {
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            marked_.clear();
        } else if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            setCollision(session, std::exchange(marked_, {}),
                         {.collision = markSolid_ ? Tile::Collision::Full : Tile::Collision::None});
        } else if (tile >= 0 && !isPolygon(tile) && std::ranges::find(marked_, tile) == marked_.end()) {
            marked_.push_back(tile);
        }
    }
    drawTile(session, textures);
    tileProperties(session);
}

void TilesPanel::tileProperties(Session& session) {
    ImGui::SeparatorText("Properties");
    ImGui::SetItemTooltip("Values that scripts can read");
    const auto change = [&](const std::string& name, std::optional<collie::Value> value) {
        loadedVersion_ = 0;  // back to what the file has, if the value is refused
        session.later([&session, path = tileset_, tile = tile_, name, value = std::move(value)] {
            session.notices().check(setTileProperty(session.document(), path, tile, name, value));
        });
    };
    ImGui::PushItemWidth(ImGui::GetFontSize() * 7.0f);
    if (const auto found = data_.tiles.find(tile_); found != data_.tiles.end()) {
        for (auto& [name, value] : found->second.properties) {
            ImGui::PushID(name.c_str());
            bool done = false;
            if (const bool* on = value.asBool()) {
                bool changed = *on;
                done = ImGui::Checkbox(name.c_str(), &changed);
                value = changed;
            } else if (const std::string* text = value.asString()) {
                std::string changed = *text;
                textField(name.c_str(), changed);
                done = ImGui::IsItemDeactivatedAfterEdit();
                value = std::move(changed);
            } else {
                double changed = value.number();
                if (ImGui::InputDouble(name.c_str(), &changed, 0.0, 0.0, "%.10g")) {
                    // Whole numbers are saved without a decimal point.
                    const bool whole = changed == std::floor(changed) && std::abs(changed) < 1e15;
                    value = whole ? collie::Value(static_cast<std::int64_t>(changed)) : collie::Value(changed);
                }
                done = ImGui::IsItemDeactivatedAfterEdit();
            }
            if (done) {
                change(name, value);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Remove")) {
                change(name, std::nullopt);
            }
            ImGui::PopID();
        }
    }
    textField("##property", property_, false, "Name");
    ImGui::SameLine();
    constexpr const char* kinds[] = {"Number", "Text", "True or false"};
    if (beginCombo("##kind", kinds[propertyKind_])) {
        for (int i = 0; i < 3; ++i) {
            if (ImGui::Selectable(kinds[i], propertyKind_ == i)) {
                propertyKind_ = i;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::PopItemWidth();
    ImGui::SameLine();
    const auto tile = data_.tiles.find(tile_);
    ImGui::BeginDisabled(property_.empty() || (tile != data_.tiles.end() && tile->second.properties.contains(property_)));
    if (ImGui::Button("Add property")) {
        const collie::Value defaults[] = {collie::Value(0), collie::Value(""), collie::Value(false)};
        change(std::exchange(property_, {}), defaults[propertyKind_]);
    }
    ImGui::EndDisabled();
}

void TilesPanel::draw(Session& session, const TextureLookup& textures, bool useKeys) {
    chooseLayer(session);
    const bool visible = ImGui::Begin("Tiles");
    if (visible) {
        if (useKeys && session.canEdit()) {
            keys(session);
        }
        if (ImGui::BeginTabBar("Pages")) {
            if (ImGui::BeginTabItem("Paint")) {
                paintPage(session, textures);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Tileset", nullptr,
                                    std::exchange(showTileset_, false) ? ImGuiTabItemFlags_SetSelected : 0)) {
                session.painting.on = session.painting.on && session.painting.stroke.has_value();
                tilesetPage(session, textures);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    } else if (!session.painting.stroke) {
        // Without the panel, nothing would say why the mouse does not select objects.
        session.painting.on = false;
    }
    ImGui::End();
    showLayers(session);
}

}  // namespace mutt::shepherd::ui
