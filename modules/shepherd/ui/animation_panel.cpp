#include <algorithm>
#include <cmath>
#include <format>
#include <initializer_list>
#include <utility>

#include "panels.h"

namespace mutt::shepherd::ui {
namespace {

constexpr const char* draggedPart = "MUTT_IMAGE_PART";  // a Rect
constexpr const char* draggedFrames = "MUTT_FRAMES";    // nothing, because the panel knows which are selected

ImVec2 fitInto(const Rect& region, float side) {
    const float scale = side / std::max({region.width, region.height, 1.0f});
    return {region.width * scale, region.height * scale};
}

// The part in the middle of a square.
void drawFrame(ImDrawList& list, const TextureLookup& textures, const labrador::AssetRef<dalmatian::Texture>& texture,
               const Rect& region, ImVec2 low, float side) {
    const ImageFilter filter(list, texture);
    const ImVec2 size = fitInto(region, side);
    const ImRect area({low.x + (side - size.x) * 0.5f, low.y + (side - size.y) * 0.5f},
                      {low.x + (side + size.x) * 0.5f, low.y + (side + size.y) * 0.5f});
    drawPart(list, textures, texture, region, {area.Min, area.GetTR(), area.Max, area.GetBL()});
}

}  // namespace

void AnimationPanel::show(std::string clip) {
    if (clip != clip_) {
        clip_ = std::move(clip);
        loadedVersion_ = 0;
        selected_.clear();
        time_ = 0.0;
    }
}

bool AnimationPanel::showsStates(Session& session) const {
    return session.engine().assets().typeOf(clip_) == poodle::AnimationStates::assetTypeName;
}

bool AnimationPanel::load(Session& session) {
    if (clip_.empty()) {
        return false;
    }
    const bool first = loadedVersion_ == 0;
    loaded_ = session.engine().assets().load<poodle::Clip>(clip_, "the editor");
    if (!loaded_) {
        loadedVersion_ = 0;
        return false;
    }
    if (loadedVersion_ != loaded_.version()) {
        auto data = readClip(session.document(), clip_);
        if (!data) {
            return false;
        }
        data_ = std::move(data).value();
        loadedVersion_ = loaded_.version();
        if (first) {
            frameSize_[0] = std::max(static_cast<int>(data_.frames.front().region.width), 1);
            frameSize_[1] = std::max(static_cast<int>(data_.frames.front().region.height), 1);
            loop_ = data_.loop;
        }
        std::erase_if(selected_, [&](std::size_t i) { return i >= data_.frames.size(); });
        duration_ = data_.frames[selected_.empty() ? 0 : selected_.front()].duration;
    }
    return true;
}

void AnimationPanel::change(Session& session, const std::string& name, ClipData data) const {
    session.later([&session, name, path = clip_, data = std::move(data)] {
        session.notices().check(changeClip(session.document(), path, name, data));
    });
}

void AnimationPanel::deleteFrames(Session& session) {
    if (selected_.size() >= data_.frames.size()) {
        session.notices().warn("A clip needs at least one frame.");
        return;
    }
    ClipData data = data_;
    for (std::size_t i = selected_.size(); i-- > 0;) {
        data.frames.erase(data.frames.begin() + static_cast<std::ptrdiff_t>(selected_[i]));
    }
    selected_.clear();
    change(session, "Delete Frames", std::move(data));
}

void AnimationPanel::settings(Session& session) {
    labrador::AssetManager& assets = session.engine().assets();
    const auto combo = [&](const char* id, const std::string& shown, const char* hint,
                           std::initializer_list<const char*> types, const auto& choose) {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
        if (beginCombo(id, shown.empty() ? hint : shown.c_str(), ImGuiComboFlags_HeightLarge)) {
            searchBox(search_);
            for (const char* type : types) {
                for (const labrador::AssetEntry* entry : assets.entriesOfType(type)) {
                    if (matchesSearch(entry->path, search_) &&
                        ImGui::Selectable(entry->path.c_str(), entry->path == shown)) {
                        choose(entry->path);
                    }
                }
            }
            ImGui::EndCombo();
        }
    };
    combo("##clip", clip_, "Choose a clip", {poodle::Clip::assetTypeName, poodle::AnimationStates::assetTypeName},
          [&](const std::string& path) { show(path); });
    ImGui::SetItemTooltip("The clip, or the animation states");
    if (showsStates(session)) {
        return;
    }
    if (!load(session)) {
        ImGui::TextWrapped("%s", clip_.empty() ? "Create clips in the Assets panel." : "This clip could not be loaded.");
        return;
    }
    ImGui::SameLine();
    combo("##image", loaded_->texture().path(), "Choose an image", {dalmatian::Texture::assetTypeName},
          [&](const std::string& path) {
              if (const auto reference = referenceTo(session.document(), path)) {
                  ClipData data = data_;
                  data.texture = *reference;
                  change(session, "Change Image", std::move(data));
              }
          });
    ImGui::SetItemTooltip("The image with the frames");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6.0f);
    ImGui::InputInt2("Frame size", frameSize_);
    ImGui::SetItemTooltip("In pixels. Cuts the image into frames that can be added to the clip.");
    ImGui::SameLine();
    // One frame or several, or all of them if none is selected.
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5.0f);
    ImGui::InputDouble("##duration", &duration_, 0.0, 0.0, "%.3f s");
    ImGui::SetItemTooltip("%s", selected_.empty() ? "How long every frame is shown"
                                                  : "How long the selected frames are shown");
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        ClipData data = data_;
        if (duration_ > 0.0 && std::isfinite(duration_)) {
            for (std::size_t i = 0; i < data.frames.size(); ++i) {
                if (selected_.empty() || std::ranges::binary_search(selected_, i)) {
                    data.frames[i].duration = duration_;
                }
            }
            change(session, "Change Duration", std::move(data));
        } else {
            session.notices().warn("A frame must be shown for longer than zero seconds.");
            duration_ = data.frames[selected_.empty() ? 0 : selected_.front()].duration;
        }
    }
    ImGui::SameLine();
    ImGui::TextUnformatted(selected_.empty() ? "for all" : "for selected");
    ImGui::SameLine();
    if (bool loops = data_.loop; ImGui::Checkbox("Loops", &loops)) {
        ClipData data = data_;
        data.loop = loops;
        loop_ = loops;
        change(session, "Change Loop", std::move(data));
    }
    ImGui::SetItemTooltip("Whether the clip starts again in the game");
    if (!selected_.empty()) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.0f);
        if (finishedText("##event", data_.frames[selected_.front()].event, event_, "Event")) {
            ClipData data = data_;
            for (const std::size_t i : selected_) {
                data.frames[i].event = event_;
            }
            change(session, "Change Event", std::move(data));
        }
        ImGui::SetItemTooltip("Scripts receive AnimationEvent with this name when a selected frame begins");
    }
}

void AnimationPanel::insert(Session& session, const Rect& region, std::size_t place) const {
    ClipData data = data_;
    place = std::min(place, data.frames.size());
    const double duration = data.frames[place == 0 ? 0 : place - 1].duration;
    data.frames.insert(data.frames.begin() + static_cast<std::ptrdiff_t>(place), {region, duration, {}});
    change(session, "Add Frame", std::move(data));
}

void AnimationPanel::image(Session& session, const TextureLookup& textures) {
    const labrador::AssetRef<dalmatian::Texture>& texture = loaded_->texture();
    if (!texture.slot() || !texture.slot()->isLoaded()) {
        ImGui::TextWrapped("The image could not be loaded.");
        return;
    }
    const std::vector<Rect> parts = cutImage(texture->size(), {frameSize_[0], frameSize_[1]});
    if (parts.empty()) {
        ImGui::TextWrapped("The image is smaller than one frame.");
        return;
    }
    const auto width = static_cast<float>(texture->size().width);
    const auto height = static_cast<float>(texture->size().height);
    // Large enough to click a frame, and otherwise as wide as the space.
    const float smallest = static_cast<float>(std::min(frameSize_[0], frameSize_[1]));
    const float scale = std::max(ImGui::GetContentRegionAvail().x / width, ImGui::GetFontSize() * 1.5f / smallest);
    const ImVec2 low = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("Image", {width * scale, height * scale});
    ImDrawList& list = *ImGui::GetWindowDrawList();
    const ImVec2 high{low.x + width * scale, low.y + height * scale};
    {
        const ImageFilter filter(list, texture);
        drawPart(list, textures, texture, {0, 0, width, height},
                 {low, ImVec2{high.x, low.y}, high, ImVec2{low.x, high.y}});
    }
    const ImVec2 mouse = ImGui::GetMousePos();
    const int columns = static_cast<int>(width) / frameSize_[0];
    const int column = static_cast<int>(std::floor((mouse.x - low.x) / scale / static_cast<float>(frameSize_[0])));
    const int row = static_cast<int>(std::floor((mouse.y - low.y) / scale / static_cast<float>(frameSize_[1])));
    const int part = column >= 0 && row >= 0 && column < columns ? row * columns + column : -1;
    const bool exists = part >= 0 && part < static_cast<int>(parts.size());
    const auto areaOf = [&](const Rect& region) {
        return ImRect(low.x + region.x * scale, low.y + region.y * scale, low.x + region.max().x * scale,
                      low.y + region.max().y * scale);
    };
    for (const Rect& region : parts) {
        const ImRect area = areaOf(region);
        list.AddRect(area.Min, area.Max, IM_COL32(255, 255, 255, 60));
    }
    if (ImGui::IsItemActivated()) {
        pressed_ = exists ? part : -1;
    }
    if (exists && ImGui::IsItemHovered()) {
        const ImRect area = areaOf(parts[static_cast<std::size_t>(part)]);
        list.AddRect(area.Min, area.Max, Colors::selection, 0.0f, 2.0f);
    }
    if (pressed_ < 0 || pressed_ >= static_cast<int>(parts.size())) {
        return;
    }
    const Rect& region = parts[static_cast<std::size_t>(pressed_)];
    if (ImGui::BeginDragDropSource()) {
        ImGui::SetDragDropPayload(draggedPart, &region, sizeof(region));
        const float side = ImGui::GetFontSize() * 4.0f;
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::Dummy({side, side});
        drawFrame(*ImGui::GetWindowDrawList(), textures, texture, region, at, side);
        ImGui::EndDragDropSource();
    } else if (ImGui::IsItemDeactivated() && part == pressed_) {
        insert(session, region, data_.frames.size());
    }
}

void AnimationPanel::drop(Session& session, std::size_t place) {
    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(draggedPart)) {
        insert(session, *static_cast<const Rect*>(payload->Data), place);
    } else if (ImGui::AcceptDragDropPayload(draggedFrames)) {
        ClipData data = data_;
        const std::size_t first = moveFrames(data.frames, selected_, place);
        for (std::size_t i = 0; i < selected_.size(); ++i) {
            selected_[i] = first + i;
        }
        change(session, "Move Frames", std::move(data));
    }
}

void AnimationPanel::timeline(Session& session, const TextureLookup& textures) {
    const ImGuiIO& io = ImGui::GetIO();
    const float side = std::max(ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() * 2.0f -
                                    ImGui::GetStyle().ScrollbarSize,
                                ImGui::GetFontSize() * 3.0f);
    ImDrawList& list = *ImGui::GetWindowDrawList();
    const std::size_t shown = frameAt(data_, time_);
    for (std::size_t i = 0; i < data_.frames.size(); ++i) {
        const ClipData::Frame& frame = data_.frames[i];
        const std::string label = std::format("Frame {}", i + 1);
        ImGui::BeginGroup();
        const ImVec2 low = ImGui::GetCursorScreenPos();
        const ImVec2 high{low.x + side, low.y + side};
        ImGui::InvisibleButton(label.c_str(), {side, side});
        const bool isSelected = std::ranges::binary_search(selected_, i);
        // A click on one of several frames only selects it alone if they are not dragged.
        const bool chosen = isSelected ? ImGui::IsItemDeactivated() && ImGui::IsItemHovered() &&
                                             !ImGui::IsMouseDragPastThreshold(ImGuiMouseButton_Left)
                                       : ImGui::IsItemActivated();
        if (chosen) {
            if (io.KeyShift && anchor_ < data_.frames.size()) {
                selected_.clear();
                for (std::size_t j = std::min(anchor_, i); j <= std::max(anchor_, i); ++j) {
                    selected_.push_back(j);
                }
            } else if (io.KeyCtrl) {
                if (isSelected) {
                    std::erase(selected_, i);
                } else {
                    selected_.insert(std::ranges::upper_bound(selected_, i), i);
                }
                anchor_ = i;
            } else {
                selected_ = {i};
                anchor_ = i;
            }
            duration_ = frame.duration;
        }
        if (ImGui::BeginDragDropSource()) {
            ImGui::SetDragDropPayload(draggedFrames, nullptr, 0);
            ImGui::Text("%d", static_cast<int>(selected_.size()));
            ImGui::EndDragDropSource();
        }
        if (ImGui::BeginDragDropTarget()) {
            const bool after = io.MousePos.x > (low.x + high.x) * 0.5f;
            const float x = after ? high.x + 2.0f : low.x - 2.0f;
            ImGui::GetForegroundDrawList()->AddLine({x, low.y}, {x, high.y}, Colors::selection, 3.0f);
            drop(session, after ? i + 1 : i);
            ImGui::EndDragDropTarget();
        }
        list.AddRectFilled(low, high, ImGui::GetColorU32(ImGuiCol_FrameBg));
        drawFrame(list, textures, loaded_->texture(), frame.region, low, side);
        const bool marked = std::ranges::binary_search(selected_, i);
        list.AddRect(low, high, marked ? Colors::selection : i == shown ? Colors::active
                                                                       : ImGui::GetColorU32(ImGuiCol_Border),
                     0.0f, marked ? 2.0f : 1.0f);
        if (frame.event.empty()) {
            ImGui::TextDisabled("%.3f s", frame.duration);
        } else {
            const ImVec2 text = ImGui::GetCursorScreenPos();
            const ImVec2 end{low.x + side, text.y + ImGui::GetTextLineHeight()};
            ImGui::PushClipRect(text, end, true);
            list.AddText(text, Colors::prefab, frame.event.c_str());
            ImGui::PopClipRect();
            ImGui::Dummy({side, ImGui::GetTextLineHeight()});
            ImGui::SetItemTooltip("%s, %.3f s", frame.event.c_str(), frame.duration);
        }
        ImGui::EndGroup();
        ImGui::SameLine();
    }
    // The rest of the line is the place after the last frame.
    const ImVec2 rest = ImGui::GetContentRegionAvail();
    if (ImGui::InvisibleButton("End", {std::max(rest.x, side), side})) {
        selected_.clear();
    }
    if (ImGui::BeginDragDropTarget()) {
        drop(session, data_.frames.size());
        ImGui::EndDragDropTarget();
    }
}

void AnimationPanel::preview(const TextureLookup& textures, double seconds) {
    double length = 0.0;
    for (const ClipData::Frame& frame : data_.frames) {
        length += frame.duration;
    }
    ClipData shown = data_;
    shown.loop = loop_;
    const bool ended = !loop_ && time_ >= length;
    if (playing_ && !ended) {
        time_ += seconds;
        // The number stays small, so that it stays exact.
        if (loop_ && time_ >= length) {
            time_ = std::fmod(time_, length);
        }
    }
    if (ImGui::Button(playing_ && !ended ? "Pause###play" : "Play###play")) {
        playing_ = !playing_ || ended;
        if (ended) {
            time_ = 0.0;
        }
    }
    ImGui::SameLine();
    ImGui::Checkbox("Loop", &loop_);
    ImGui::SetItemTooltip("Only for this preview");
    const std::size_t number = frameAt(shown, time_);
    ImGui::TextDisabled("Frame %d of %d", static_cast<int>(number) + 1, static_cast<int>(data_.frames.size()));
    const ImVec2 space = ImGui::GetContentRegionAvail();
    const float side = std::max(std::min(space.x, space.y), 1.0f);
    const ImVec2 low = ImGui::GetCursorScreenPos();
    ImGui::Dummy({side, side});
    drawFrame(*ImGui::GetWindowDrawList(), textures, loaded_->texture(), data_.frames[number].region, low, side);
}

void AnimationPanel::draw(Session& session, const TextureLookup& textures, double seconds) {
    focused_ = false;
    if (ImGui::Begin("Animation")) {
        focused_ = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);
        settings(session);
        if (showsStates(session)) {
            states_.draw(session, clip_);
        } else if (loaded_ && loadedVersion_ != 0 && !data_.frames.empty()) {
            const float unit = ImGui::GetFontSize();
            ImGui::BeginChild("Parts", {unit * 16.0f, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX,
                              ImGuiWindowFlags_HorizontalScrollbar);
            image(session, textures);
            ImGui::EndChild();
            ImGui::SameLine();
            ImGui::BeginChild("Timeline", {-unit * 11.0f, 0}, ImGuiChildFlags_Borders,
                              ImGuiWindowFlags_HorizontalScrollbar);
            timeline(session, textures);
            ImGui::EndChild();
            ImGui::SameLine();
            ImGui::BeginChild("Preview", {0, 0}, ImGuiChildFlags_Borders);
            preview(textures, seconds);
            ImGui::EndChild();
        }
    }
    ImGui::End();
}

}  // namespace mutt::shepherd::ui
