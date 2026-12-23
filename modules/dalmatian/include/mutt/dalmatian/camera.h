#pragma once

#include "mutt/basenji/math.h"
#include "mutt/corgi/component.h"
#include "mutt/dalmatian/view.h"

namespace mutt::dalmatian {

// Decides what part of the world is shown. See docs/specs/dalmatian.md §4.
class Camera final : public corgi::Component {
public:
    float height() const { return height_; }
    void setHeight(float height) { height_ = height; }
    Color background() const { return background_; }
    void setBackground(Color background) { background_ = background; }
    int priority() const { return priority_; }
    void setPriority(int priority) { priority_ = priority; }
    Handle<corgi::GameObject> follow() const { return follow_; }
    void setFollow(Handle<corgi::GameObject> target) { follow_ = target; }
    Vec2 followOffset() const { return followOffset_; }
    void setFollowOffset(Vec2 offset) { followOffset_ = offset; }

    // Uses the blended position, the same one that is drawn.
    View view(float alpha) const;
    // Moves to the target, if there is one.
    void updateFollow(float alpha);

    // The active camera with the highest priority, or the older one of equals. nullptr if there is none.
    static Camera* find(corgi::World& world);

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::None; }

private:
    float height_ = 10.0f;
    Color background_ = Color::black();
    int priority_ = 0;
    Handle<corgi::GameObject> follow_;
    Vec2 followOffset_;
};

}  // namespace mutt::dalmatian
