#include <algorithm>
#include <array>
#include <cfloat>
#include <format>
#include <limits>
#include <map>
#include <utility>

#include "imgui_internal.h"
#include "mutt/collie/registry.h"
#include "mutt/dalmatian/texture.h"
#include "mutt/engine/engine.h"
#include "mutt/labrador/asset_manager.h"
#include "panels.h"

namespace mutt::shepherd::ui {
namespace {

using collie::Kind;
using collie::Property;
using collie::PropertyType;
using collie::Var;
using corgi::GameObject;

constexpr const char* mixedText = "mixed";

// Shows "mixed" in place of the value of a control, until the user starts to use it.
class MixedScope {
public:
    MixedScope(bool mixed, const char* id) : active_(mixed && ImGui::GetActiveID() != ImGui::GetID(id)) {
        if (active_) {
            ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0, 0, 0, 0));
        }
    }
    ~MixedScope() {
        if (active_) {
            ImGui::PopStyleColor();
            const ImVec2 low = ImGui::GetItemRectMin();
            const ImVec2 padding = ImGui::GetStyle().FramePadding;
            ImGui::GetWindowDrawList()->AddText({low.x + padding.x, low.y + padding.y},
                                                ImGui::GetColorU32(ImGuiCol_TextDisabled), mixedText);
        }
    }
    MixedScope(const MixedScope&) = delete;
    MixedScope& operator=(const MixedScope&) = delete;

private:
    bool active_;
};

double numberOf(const Var& value) {
    if (const auto* whole = value.get<std::int64_t>()) {
        return static_cast<double>(*whole);
    }
    const auto* number = value.get<double>();
    return number ? *number : 0.0;
}

std::string textOf(const Var& value) {
    const auto* text = value.get<std::string>();
    return text ? *text : std::string();
}

const Var& back(const std::vector<Var>& values) { return values.back(); }

// The same part of every value, such as one field of a struct.
template <class Part>
std::vector<Var> partsOf(const std::vector<Var>& values, Part part) {
    std::vector<Var> parts;
    parts.reserve(values.size());
    for (const Var& value : values) {
        parts.push_back(part(value));
    }
    return parts;
}

std::string shortName(const std::string& path) {
    const auto slash = path.find_last_of('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

// The search box at the top of a list of choices.
void searchBox(std::string& search) {
    if (ImGui::IsWindowAppearing()) {
        search.clear();
        ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##search", "Search", &search);
}

}  // namespace

// --- Controls ---

InspectorPanel::Edit InspectorPanel::numberControl(const char* id, const Property& property, bool whole,
                                                   const Values& values) {
    const MixedScope mixed(!allEqual(values), id);
    // A slider over a very large range could not be used.
    const bool slider = property.min && property.max && *property.max - *property.min <= 1000.0;
    constexpr auto flags = ImGuiSliderFlags_AlwaysClamp;
    if (whole) {
        const auto limit = [&](const std::optional<double>& bound, std::int64_t otherwise) {
            return bound ? static_cast<std::int64_t>(*bound) : otherwise;
        };
        const std::int64_t low = limit(property.min, std::numeric_limits<std::int32_t>::min());
        const std::int64_t high = limit(property.max, std::numeric_limits<std::int32_t>::max());
        auto value = static_cast<std::int64_t>(numberOf(back(values)));
        const auto speed = static_cast<float>(property.step.value_or(0.1));
        const bool changed = slider ? ImGui::SliderScalar(id, ImGuiDataType_S64, &value, &low, &high, "%lld", flags)
                                    : ImGui::DragScalar(id, ImGuiDataType_S64, &value, speed, &low, &high, "%lld", flags);
        return changed ? Edit([value](const Var&) { return Var(value); }) : std::nullopt;
    }
    const double low = property.min.value_or(-std::numeric_limits<float>::max());
    const double high = property.max.value_or(std::numeric_limits<float>::max());
    double value = numberOf(back(values));
    const auto speed = static_cast<float>(property.step.value_or(0.05));
    const bool changed = slider ? ImGui::SliderScalar(id, ImGuiDataType_Double, &value, &low, &high, "%.3f", flags)
                                : ImGui::DragScalar(id, ImGuiDataType_Double, &value, speed, &low, &high, "%.3f", flags);
    return changed ? Edit([value](const Var&) { return Var(value); }) : std::nullopt;
}

// Vec2 and Rect. Each number is a control of its own, so that the others can stay different.
InspectorPanel::Edit InspectorPanel::partsControl(const Property& property, const Values& values) {
    const bool rect = back(values).get<Rect>() != nullptr;
    const auto part = [](Var& value, int index) -> float* {
        if (auto* vector = std::get_if<Vec2>(&value.data)) {
            return std::array{&vector->x, &vector->y}[static_cast<std::size_t>(index)];
        }
        if (auto* area = std::get_if<Rect>(&value.data)) {
            return std::array{&area->x, &area->y, &area->width, &area->height}[static_cast<std::size_t>(index)];
        }
        return nullptr;
    };
    Property number;
    number.step = property.step;
    Edit result;
    const float gap = ImGui::GetStyle().ItemInnerSpacing.x;
    const float letter = ImGui::CalcTextSize("W").x + gap;
    const float width = (ImGui::CalcItemWidth() - gap) * 0.5f;
    for (int i = 0; i < (rect ? 4 : 2); ++i) {
        if (i % 2 == 1) {
            ImGui::SameLine(0.0f, gap);
        }
        static constexpr std::array names{"X", "Y", "W", "H"};
        const char* name = names[static_cast<std::size_t>(i)];
        ImGui::AlignTextToFramePadding();
        const float start = ImGui::GetCursorPosX();
        ImGui::TextDisabled("%s", name);
        ImGui::SameLine();
        ImGui::SetCursorPosX(start + letter);
        ImGui::SetNextItemWidth(width - letter);
        const auto numbers = partsOf(values, [&](Var value) {
            const float* found = part(value, i);
            return Var(static_cast<double>(found ? *found : 0.0f));
        });
        if (const Edit edit = numberControl((std::string("##") + name).c_str(), number, false, numbers)) {
            const auto changed = static_cast<float>(numberOf((*edit)({})));
            result = [part, i, changed](const Var& old) {
                Var value = old;
                if (float* target = part(value, i)) {
                    *target = changed;
                }
                return value;
            };
        }
    }
    return result;
}

InspectorPanel::Edit InspectorPanel::structControl(Session& session, const PropertyType& type, const Values& values) {
    Edit result;
    if (!type.type) {
        return result;
    }
    for (const Property& field : type.type->properties) {
        if (field.readOnly) {
            continue;
        }
        ImGui::PushID(field.name.c_str());
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(field.label.c_str());
        if (!field.tooltip.empty()) {
            ImGui::SetItemTooltip("%s", field.tooltip.c_str());
        }
        const auto parts = partsOf(values, [&](const Var& value) {
            const auto* fields = value.get<collie::VarStruct>();
            const Var* found = fields ? fields->find(field.name) : nullptr;
            return found ? *found : field.defaultValue;
        });
        if (const Edit edit = control(session, field, field.type, parts)) {
            result = [edit, name = field.name](const Var& old) {
                Var value = old;
                if (auto* fields = std::get_if<collie::VarStruct>(&value.data)) {
                    for (auto& [key, item] : fields->fields) {
                        if (key == name) {
                            item = (*edit)(item);
                            return value;
                        }
                    }
                    fields->fields.emplace_back(name, (*edit)({}));
                }
                return value;
            };
        }
        ImGui::PopID();
    }
    return result;
}

InspectorPanel::Edit InspectorPanel::arrayControl(Session& session, const Property& property, const PropertyType& type,
                                                  const Values& values) {
    const auto sizeOf = [](const Var& value) {
        const auto* list = value.get<collie::VarList>();
        return list ? list->size() : std::size_t{0};
    };
    const std::size_t count = sizeOf(back(values));
    if (!type.element ||
        std::ranges::any_of(values, [&](const Var& value) { return sizeOf(value) != count; })) {
        ImGui::TextDisabled("%s", mixedText);
        return std::nullopt;
    }
    // Changes the list of each object.
    const auto change = [](std::function<void(collie::VarList&)> make) {
        return Edit([make = std::move(make)](const Var& old) {
            Var value = old;
            if (auto* list = std::get_if<collie::VarList>(&value.data)) {
                make(*list);
            }
            return value;
        });
    };
    Edit result;
    const float button = ImGui::GetFrameHeight();
    const float gap = ImGui::GetStyle().ItemInnerSpacing.x;
    const float width = ImGui::CalcItemWidth();
    for (std::size_t i = 0; i < count; ++i) {
        ImGui::PushID(static_cast<int>(i));
        ImGui::Button("=", {button, 0});
        ImGui::SetItemTooltip("Drag to change the order");
        if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceNoPreviewTooltip)) {
            // The list is part of the name, so that items cannot be dropped on another one.
            const std::string name = std::format("ITEM{:08X}", listId_);
            ImGui::SetDragDropPayload(name.c_str(), &i, sizeof(i));
            ImGui::EndDragDropSource();
        }
        if (ImGui::BeginDragDropTarget()) {
            const std::string name = std::format("ITEM{:08X}", listId_);
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(name.c_str())) {
                const std::size_t from = *static_cast<const std::size_t*>(payload->Data);
                result = change([from, i](collie::VarList& list) {
                    if (from < list.size() && i < list.size()) {
                        Var item = std::move(list[from]);
                        list.erase(list.begin() + static_cast<std::ptrdiff_t>(from));
                        list.insert(list.begin() + static_cast<std::ptrdiff_t>(i), std::move(item));
                    }
                });
            }
            ImGui::EndDragDropTarget();
        }
        ImGui::SameLine(0.0f, gap);
        ImGui::BeginGroup();
        ImGui::PushItemWidth(width - 2.0f * (button + gap));
        const auto items = partsOf(values, [&](const Var& value) { return (*value.get<collie::VarList>())[i]; });
        if (const Edit edit = control(session, property, *type.element, items)) {
            result = change([edit, i](collie::VarList& list) {
                if (i < list.size()) {
                    list[i] = (*edit)(list[i]);
                }
            });
        }
        ImGui::PopItemWidth();
        ImGui::EndGroup();
        ImGui::SameLine(0.0f, gap);
        if (ImGui::Button("x", {button, 0})) {
            result = change([i](collie::VarList& list) {
                if (i < list.size()) {
                    list.erase(list.begin() + static_cast<std::ptrdiff_t>(i));
                }
            });
        }
        ImGui::SetItemTooltip("Remove");
        ImGui::PopID();
    }
    if (ImGui::Button("Add", {width, 0})) {
        // The last item is often close to what the next one should be.
        const Var fresh = initialValue(*type.element);
        result = change([fresh](collie::VarList& list) { list.push_back(list.empty() ? fresh : list.back()); });
    }
    return result;
}

InspectorPanel::Edit InspectorPanel::assetControl(Session& session, const PropertyType& type, const Values& values) {
    Edit result;
    const auto pathOf = [](const Var& value) {
        const auto* asset = value.get<collie::AssetPointer>();
        return asset && *asset ? (*asset)->path() : std::string();
    };
    const auto* pointer = back(values).get<collie::AssetPointer>();
    const auto slot = pointer ? std::dynamic_pointer_cast<labrador::AssetSlot>(*pointer) : nullptr;
    const bool mixed = !allEqual(values);
    if (!mixed && slot && type.assetType == dalmatian::Texture::assetTypeName && textures_ && *textures_) {
        const labrador::AssetRef<dalmatian::Texture> texture(slot);
        const ImTextureID id = texture ? (*textures_)(texture->place().texture) : ImTextureID_Invalid;
        if (id != ImTextureID_Invalid) {
            const float size = ImGui::GetFrameHeight() * 2.0f;
            const auto width = static_cast<float>(texture->size().width);
            const auto height = static_cast<float>(texture->size().height);
            const float scale = size / std::max({width, height, 1.0f});
            const Rect area = texture->textureArea({0, 0, width, height});
            ImGui::Image(ImTextureRef(id), {width * scale, height * scale}, {area.x, area.y},
                         {area.x + area.width, area.y + area.height});
        }
    }
    const std::string path = pathOf(back(values));
    const bool broken = !mixed && slot && !slot->isLoaded();
    if (broken) {
        ImGui::PushStyleColor(ImGuiCol_Text, Colors::error);
    }
    const std::string preview = mixed ? mixedText : path.empty() ? "None" : shortName(path);
    const bool open = beginCombo("##asset", preview.c_str(), ImGuiComboFlags_HeightLarge);
    if (broken) {
        ImGui::PopStyleColor();
    }
    if (!open) {
        if (!mixed && !path.empty()) {
            ImGui::SetItemTooltip("%s%s", path.c_str(), broken ? "\nThis file could not be loaded." : "");
        }
        return result;
    }
    searchBox(search_);
    if (search_.empty() && ImGui::Selectable("None", !mixed && path.empty())) {
        result = [](const Var&) { return Var(); };
    }
    labrador::AssetManager& assets = session.engine().assets();
    for (const labrador::AssetEntry* entry : assets.entriesOfType(type.assetType)) {
        if (matchesSearch(entry->path, search_) && ImGui::Selectable(entry->path.c_str(), entry->path == path)) {
            const Var asset = collie::AssetPointer(
                assets.loadUntyped({entry->id, entry->path}, type.assetType, "the editor"));
            result = [asset](const Var&) { return asset; };
        }
    }
    ImGui::EndCombo();
    return result;
}

InspectorPanel::Edit InspectorPanel::referenceControl(Session& session, const PropertyType& type,
                                                      const Values& values) {
    Edit result;
    const SceneObjects& document = session.objects();
    const bool mixed = !allEqual(values);
    const Var& value = back(values);
    const std::string preview = mixed ? mixedText : value.isNull() ? "None" : referenceLabel(document, value);
    if (beginCombo("##reference", preview.c_str(), ImGuiComboFlags_HeightLarge)) {
        searchBox(search_);
        if (search_.empty() && ImGui::Selectable("None", !mixed && value.isNull())) {
            result = [](const Var&) { return Var(); };
        }
        int number = 0;
        for (const ReferenceChoice& choice : referenceChoices(document, type)) {
            ImGui::PushID(number++);
            if (matchesSearch(choice.label, search_) &&
                ImGui::Selectable(choice.label.c_str(), !mixed && choice.value == value)) {
                result = [chosen = choice.value](const Var&) { return chosen; };
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    if (ImGui::BeginDragDropTarget()) {
        const ImGuiPayload* payload = ImGui::GetDragDropPayload();
        if (payload && payload->IsDataType(draggedObjects) && payload->DataSize == static_cast<int>(sizeof(Id64))) {
            const auto reference = referenceTo(document, type, *static_cast<const Id64*>(payload->Data));
            // An object without the right component cannot be dropped here.
            if (reference && ImGui::AcceptDragDropPayload(draggedObjects)) {
                result = [reference](const Var&) { return *reference; };
            }
        }
        ImGui::EndDragDropTarget();
    }
    return result;
}

InspectorPanel::Edit InspectorPanel::control(Session& session, const Property& property, const PropertyType& type,
                                             const Values& values) {
    const Var& value = back(values);
    const bool mixed = !allEqual(values);
    const bool isReference = type.kind == Kind::Object || type.kind == Kind::Component || type.kind == Kind::Asset;
    // A value that may be missing has a box to switch it on. References have "None" instead.
    if (type.optional && !isReference) {
        PropertyType filled = type;
        filled.optional = false;
        bool present = !value.isNull();
        const bool differs = std::ranges::any_of(values, [&](const Var& v) { return v.isNull() == present; });
        ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, differs);
        const bool toggled = ImGui::Checkbox("##present", &present);
        ImGui::PopItemFlag();
        if (toggled) {
            return Edit([present, filled](const Var& old) {
                return !present ? Var() : old.isNull() ? initialValue(filled) : old;
            });
        }
        if (value.isNull() || differs) {
            return std::nullopt;
        }
        ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
        ImGui::BeginGroup();
        ImGui::PushItemWidth(ImGui::CalcItemWidth() - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemInnerSpacing.x);
        Edit result = control(session, property, filled, values);
        ImGui::PopItemWidth();
        ImGui::EndGroup();
        return result;
    }

    // A list of names, from an enum or from the project.
    const auto choose = [&](const std::vector<std::string>& names) -> Edit {
        Edit result;
        const std::string current = textOf(value);
        if (beginCombo("##choice", mixed ? mixedText : current.c_str())) {
            for (const std::string& name : names) {
                if (ImGui::Selectable(name.c_str(), !mixed && name == current)) {
                    result = [name](const Var&) { return Var(name); };
                }
            }
            ImGui::EndCombo();
        }
        return result;
    };

    switch (type.kind) {
        case Kind::Bool: {
            const bool* checked = value.get<bool>();
            bool on = checked && *checked;
            ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, mixed);
            const bool changed = ImGui::Checkbox("##bool", &on);
            ImGui::PopItemFlag();
            return changed ? Edit([on](const Var&) { return Var(on); }) : std::nullopt;
        }
        case Kind::Int32:
        case Kind::Int64: return numberControl("##number", property, true, values);
        case Kind::Float:
        case Kind::Double: return numberControl("##number", property, false, values);
        case Kind::String: {
            if (!property.choices.empty()) {
                return choose(namedChoices(session.engine(), property.choices));
            }
            std::string text = mixed ? std::string() : textOf(value);
            if (textField("##text", text, property.multiline, mixed ? mixedText : nullptr)) {
                return Edit([text](const Var&) { return Var(text); });
            }
            return std::nullopt;
        }
        case Kind::Vec2:
        case Kind::Rect: return partsControl(property, values);
        case Kind::Color: {
            const auto* stored = value.get<Color>();
            const Color color = stored ? *stored : Color::white();
            std::array channels{color.r, color.g, color.b, color.a};
            const bool changed = ImGui::ColorEdit4("##color", channels.data(),
                                                   ImGuiColorEditFlags_AlphaPreviewHalf | ImGuiColorEditFlags_AlphaBar);
            if (mixed) {
                ImGui::SetItemTooltip("%s", mixedText);
            }
            return changed ? Edit([channels](const Var&) {
                return Var(Color{channels[0], channels[1], channels[2], channels[3]});
            }) : std::nullopt;
        }
        case Kind::Enum: {
            std::vector<std::string> names;
            if (type.type) {
                for (const auto& [name, number] : type.type->enumerators) {
                    names.push_back(name);
                }
            }
            return choose(names);
        }
        case Kind::Struct: return structControl(session, type, values);
        case Kind::Array: {
            const ImGuiID outer = std::exchange(listId_, ImGui::GetID("list"));
            Edit result = arrayControl(session, property, type, values);
            listId_ = outer;
            return result;
        }
        case Kind::Asset: return assetControl(session, type, values);
        case Kind::Object:
        case Kind::Component: return referenceControl(session, type, values);
        default: ImGui::TextDisabled("Cannot be shown"); return std::nullopt;
    }
}

// --- Panel ---

void InspectorPanel::drawProperty(Session& session, const ComponentGroup& group, const Property& property) {
    const Values values = propertyValues(session.objects(), group, property);
    if (values.empty()) {
        return;
    }
    ImGui::PushID(property.name.c_str());
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    const bool differs = std::ranges::any_of(values, [&](const Var& value) { return value != property.defaultValue; });
    const bool foldable = property.type.kind == Kind::Struct || property.type.kind == Kind::Array;
    bool open = true;
    ImGui::AlignTextToFramePadding();
    if (foldable) {
        open = ImGui::TreeNodeEx("##fold", ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_NoTreePushOnOpen);
        ImGui::SameLine(0.0f, 0.0f);
    }
    if (differs && isPartOfScene(property)) {
        boldText(property.label);
    } else {
        ImGui::TextUnformatted(property.label.c_str());
    }
    if (!property.tooltip.empty()) {
        ImGui::SetItemTooltip("%s", property.tooltip.c_str());
    }
    ImGui::TableNextColumn();
    if (open) {
        ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x);
        ImGui::BeginDisabled(property.readOnly);
        if (const Edit edit = control(session, property, property.type, values)) {
            session.change("Change " + property.label, [&](CommandScope& scope) {
                changeProperty(scope, session.objects(), group, property, *edit);
            });
        }
        ImGui::EndDisabled();
        ImGui::PopItemWidth();
    } else {
        ImGui::TextDisabled("...");
    }
    ImGui::TableNextColumn();
    if (differs && isPartOfScene(property) && resetButton("##reset")) {
        session.change("Reset " + property.label,
                       [&](CommandScope& scope) { resetProperty(scope, group, property); });
    }
    ImGui::PopID();
}

void InspectorPanel::drawComponent(Session& session, const ComponentGroup& group) {
    const float size = ImGui::GetFrameHeight();
    const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    const std::string& title = group.title;
    // The space is for the box that switches the component on and off.
    const std::string header = (group.isTransform ? "" : "   ") + title + "###header";
    const bool open = ImGui::CollapsingHeader(header.c_str(),
                                              ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_AllowOverlap);
    const bool playing = session.game() != nullptr;
    const bool menu = !group.isTransform && !playing && ImGui::BeginPopupContextItem("Component menu");
    if (menu) {
        if (ImGui::MenuItem("Remove component")) {
            session.later([&session, group] {
                CommandScope edit(session.document(), "Remove " + group.title);
                removeComponents(edit, group);
                session.notices().check(edit.commit());
            });
        }
        ImGui::EndPopup();
    }
    if (group.type && !group.type->description.empty()) {
        ImGui::SetItemTooltip("%s", group.type->description.c_str());
    }
    if (!group.isTransform) {
        ImGui::SameLine(ImGui::GetTreeNodeToLabelSpacing() + ImGui::GetStyle().WindowPadding.x * 0.5f);
        const std::vector<bool> enabled = enabledValues(session.objects(), group);
        bool on = !enabled.empty() && enabled.back();
        ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, std::ranges::find(enabled, !on) != enabled.end());
        const ImVec2 padding = ImGui::GetStyle().FramePadding;
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + padding.y - 1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {1.0f, 1.0f});
        if (ImGui::Checkbox("##enabled", &on)) {
            session.change((on ? "Enable " : "Disable ") + title,
                           [&](CommandScope& edit) { setEnabled(edit, group, on); });
        }
        ImGui::PopStyleVar();
        ImGui::PopItemFlag();
        ImGui::SetItemTooltip("Enabled");
        ImGui::SameLine(right - size);
        ImGui::BeginDisabled(playing);
        if (ImGui::Button("x", {size, 0})) {
            ImGui::OpenPopup("Remove");
        }
        ImGui::SetItemTooltip("Remove component");
        ImGui::EndDisabled();
        if (ImGui::BeginPopup("Remove")) {
            if (ImGui::MenuItem(("Remove " + title).c_str())) {
                session.later([&session, group, title] {
                    CommandScope edit(session.document(), "Remove " + title);
                    removeComponents(edit, group);
                    session.notices().check(edit.commit());
                });
            }
            ImGui::EndPopup();
        }
    }
    if (!open) {
        return;
    }
    if (!group.type) {
        ImGui::PushTextWrapPos();
        ImGui::TextDisabled("This editor does not know this component. It cannot be edited, and is kept when saving.");
        ImGui::PopTextWrapPos();
        return;
    }
    if (ImGui::BeginTable("Properties", 3, ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.42f);
        ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.58f);
        ImGui::TableSetupColumn("Reset", ImGuiTableColumnFlags_WidthFixed, size);
        for (const Property& property : group.type->properties) {
            // Others, such as the velocity of a body, only mean something while the game runs.
            if (isPartOfScene(property) || playing) {
                drawProperty(session, group, property);
            }
        }
        if (group.own) {
            // They can have the same names as those above.
            ImGui::PushID("own");
            for (const Property& property : group.own->properties) {
                drawProperty(session, group, property);
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (playing) {
        return;
    }
    for (const std::string& name : unusedProperties(session.objects(), group)) {
        ImGui::PushID(name.c_str());
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s (unused)", name.c_str());
        ImGui::SetItemTooltip("The script no longer declares this property. Its value stays in the file until it is removed.");
        ImGui::SameLine(right - size);
        if (ImGui::Button("x", {size, 0})) {
            session.later([&session, group, name] {
                CommandScope edit(session.document(), "Remove " + name);
                removeUnusedProperty(edit, group, name);
                session.notices().check(edit.commit());
            });
        }
        ImGui::SetItemTooltip("Remove this value");
        ImGui::PopID();
    }
}

void InspectorPanel::drawObjects(Session& session, const std::vector<Id64>& objects) {
    const SceneObjects& document = session.objects();
    const GameObject& last = *document.find(objects.back());
    const auto mixed = [&](auto value) {
        return std::ranges::any_of(objects, [&](Id64 id) { return value(*document.find(id)) != value(last); });
    };
    const auto setAll = [&](const char* name, const char* property, const Var& value) {
        session.change(name, [&](CommandScope& edit) {
            for (const Id64 id : objects) {
                edit.object(id).set(property, value);
            }
        });
    };
    const auto check = [&](const char* label, const char* name, const char* property, auto value) {
        bool on = value(last);
        ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, mixed(value));
        if (ImGui::Checkbox(label, &on)) {
            setAll(name, property, on);
        }
        ImGui::PopItemFlag();
    };
    check("##active", "Change Active", "active", [](const GameObject& object) { return object.active(); });
    ImGui::SetItemTooltip("Active");
    ImGui::SameLine();
    const bool differentNames = mixed([](const GameObject& object) { return object.name(); });
    std::string name = differentNames ? std::string() : last.name();
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (textField("##name", name, false, differentNames ? mixedText : nullptr)) {
        setAll("Rename", "name", name);
    }
    check("Run while paused", "Change Run While Paused", "runWhilePaused",
          [](const GameObject& object) { return object.runWhilePaused(); });
    if (objects.size() > 1) {
        ImGui::TextDisabled("%d objects", static_cast<int>(objects.size()));
    } else if (const std::string problem = problemOf(last); !problem.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, Colors::warning);
        ImGui::PushTextWrapPos();
        ImGui::TextUnformatted(problem.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
    }
    ImGui::Spacing();
}

void InspectorPanel::drawAddComponent(Session& session, const std::vector<Id64>& objects) {
    const float width = ImGui::GetContentRegionAvail().x;
    ImGui::Spacing();
    if (ImGui::Button("Add component", {width, 0})) {
        ImGui::OpenPopup("Components");
    }
    ImGui::SetNextWindowSize({std::max(width, ImGui::GetFontSize() * 16.0f), ImGui::GetFontSize() * 24.0f});
    if (!ImGui::BeginPopup("Components")) {
        return;
    }
    searchBox(search_);
    ImGui::BeginChild("List");
    std::string chosen;
    std::string script;
    std::string category;
    for (const ComponentChoice& choice : componentChoices(session.engine().registry())) {
        // Scripts are offered by their files below.
        if (choice.name == "Script" || !matchesSearch(collie::labelFor(choice.name), search_)) {
            continue;
        }
        if (choice.category != category) {
            category = choice.category;
            ImGui::SeparatorText(category.c_str());
        }
        if (ImGui::Selectable(collie::labelFor(choice.name).c_str())) {
            chosen = choice.name;
        }
        if (!choice.description.empty()) {
            ImGui::SetItemTooltip("%s", choice.description.c_str());
        }
    }
    bool first = true;
    for (const labrador::AssetEntry* entry : session.engine().assets().entriesOfType("Script")) {
        if (matchesSearch(entry->path, search_)) {
            if (std::exchange(first, false)) {
                ImGui::SeparatorText("Scripts");
            }
            if (ImGui::Selectable(entry->path.c_str())) {
                chosen = "Script";
                script = entry->path;
            }
        }
    }
    ImGui::EndChild();
    if (!chosen.empty()) {
        ImGui::CloseCurrentPopup();
        session.later([&session, objects, chosen, script] {
            const auto countOf = [&] {
                std::map<std::string, int> counts;
                for (const auto* component : session.document().find(objects.back())->allComponents()) {
                    ++counts[std::string(component->typeName())];
                }
                return counts;
            };
            const auto before = countOf();
            CommandScope edit(session.document(), "Add " + collie::labelFor(chosen));
            for (const Id64 id : objects) {
                auto object = edit.object(id);
                const Id64 component = object.addComponent(chosen);
                if (!script.empty() && !edit.error()) {
                    object.set(component, "script",
                               collie::AssetPointer(session.engine().assets().loadUntyped({{}, script}, "Script",
                                                                                          "the editor")));
                }
            }
            if (!session.notices().check(edit.commit())) {
                return;
            }
            std::string also;
            for (const auto& [name, count] : countOf()) {
                const auto old = before.find(name);
                if (name != chosen && count > (old == before.end() ? 0 : old->second)) {
                    also += (also.empty() ? "" : ", ") + collie::labelFor(name);
                }
            }
            if (!also.empty()) {
                session.notices().inform(
                    std::format("Also added {}, because {} needs it.", also, collie::labelFor(chosen)));
            }
        });
    }
    ImGui::EndPopup();
}

void InspectorPanel::draw(Session& session, const TextureLookup& textures) {
    textures_ = &textures;
    if (ImGui::Begin("Inspector")) {
        const std::vector<Id64> objects = session.selection.existing(session.objects());
        if (objects.empty()) {
            ImGui::TextDisabled("Nothing is selected.");
        } else {
            // Another selection has other controls, so that one that is still active cannot change the wrong objects.
            ImGui::PushID(objects.back().toString().c_str());
            ImGui::PushID(static_cast<int>(objects.size()));
            drawObjects(session, objects);
            int number = 0;
            for (const ComponentGroup& group : commonComponents(session.objects(), objects)) {
                ImGui::PushID(number++);
                drawComponent(session, group);
                ImGui::PopID();
            }
            if (!session.game()) {
                drawAddComponent(session, objects);
            }
            ImGui::PopID();
            ImGui::PopID();
        }
    }
    ImGui::End();
    textures_ = nullptr;
}

}  // namespace mutt::shepherd::ui
