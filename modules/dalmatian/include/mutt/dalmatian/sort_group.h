#pragma once

#include "mutt/corgi/component.h"

namespace mutt::dalmatian {

// Makes everything that its object and the objects below draw one item of a layer that is sorted by height.
// See docs/specs/dalmatian.md §7.7.
class SortGroup final : public corgi::Component {
public:
    int order() const { return order_; }
    void setOrder(int order) { order_ = order; }
    // From the position of the object to its foot, in the space of the object.
    Vec2 sortOffset() const { return sortOffset_; }
    void setSortOffset(Vec2 offset) { sortOffset_ = offset; }

    // The outermost one that a component belongs to, if there is one.
    static const SortGroup* of(const corgi::Component& component);

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::None; }

private:
    int order_ = 0;
    Vec2 sortOffset_;
};

}  // namespace mutt::dalmatian
