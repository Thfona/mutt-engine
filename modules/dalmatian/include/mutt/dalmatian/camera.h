#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "mutt/basenji/math.h"
#include "mutt/corgi/component.h"
#include "mutt/dalmatian/material.h"
#include "mutt/dalmatian/resolution.h"
#include "mutt/dalmatian/view.h"

namespace mutt::dalmatian {

// Decides what part of the world is shown. See docs/specs/dalmatian.md §4 and §7.4.
class Camera final : public corgi::Component {
public:
    float height() const { return height_; }
    void setHeight(float height) { height_ = height; }
    float zoom() const { return zoom_; }
    void setZoom(float zoom) { zoom_ = std::max(zoom, 0.001f); }
    Color background() const { return background_; }
    void setBackground(Color background) { background_ = background; }
    int priority() const { return priority_; }
    void setPriority(int priority) { priority_ = priority; }
    // The view stays inside this area of the world. An area without a size is no limit.
    Rect bounds() const { return bounds_; }
    void setBounds(Rect bounds) { bounds_ = bounds; }

    Handle<corgi::GameObject> follow() const { return follow_; }
    void setFollow(Handle<corgi::GameObject> target) { follow_ = target; }
    Vec2 followOffset() const { return followOffset_; }
    void setFollowOffset(Vec2 offset) { followOffset_ = offset; }
    // Seconds to cover about 63% of the distance to the target.
    float smoothTime() const { return smoothTime_; }
    void setSmoothTime(float seconds) { smoothTime_ = seconds; }
    // The target can move in an area of this size without moving the camera. It turns with the camera.
    Vec2 deadZone() const { return deadZone_; }
    void setDeadZone(Vec2 size) { deadZone_ = size; }
    // Full-screen effects for the picture of the world, in this order.
    const std::vector<labrador::AssetRef<MaterialAsset>>& effects() const { return effects_; }
    void setEffects(std::vector<labrador::AssetRef<MaterialAsset>> effects) { effects_ = std::move(effects); }
    // Jumps to the target the next time the camera moves.
    void snap() { snap_ = true; }

    // Uses the blended position, the same one that is drawn. The object may be outside the bounds, but the view is not.
    View view(float alpha, const ScreenLayout& layout) const;
    // Moves to the target, if there is one. The time is that of the frame.
    void updateFollow(float alpha, float seconds);

    // The active camera with the highest priority, or the older one of equals. nullptr if there is none.
    static Camera* find(corgi::World& world);

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::None; }

private:
    float height_ = 10.0f;
    float zoom_ = 1.0f;
    Color background_ = Color::black();
    int priority_ = 0;
    Rect bounds_;
    Handle<corgi::GameObject> follow_;
    Vec2 followOffset_;
    float smoothTime_ = 0.0f;
    Vec2 deadZone_;
    std::vector<labrador::AssetRef<MaterialAsset>> effects_;

    bool snap_ = true;
    // Where the camera is going, and what the target was then.
    Vec2 goal_;
    Handle<corgi::GameObject> followed_;
    std::uint32_t teleports_ = 0;
};

}  // namespace mutt::dalmatian
