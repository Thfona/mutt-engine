#pragma once

#include <span>
#include <vector>

#include "mutt/shepherd/document.h"

namespace mutt::shepherd {

// The selected objects by file ID, from the first to the most recently selected. An ID stays selected while undo has
// removed its object, so that redo brings both back.
class Selection {
public:
    std::span<const Id64> ids() const { return ids_; }
    bool contains(Id64 id) const;
    bool empty() const { return ids_.empty(); }

    void set(std::vector<Id64> ids);
    // Makes it the most recent one, even if it is selected already.
    void add(Id64 id);
    void remove(Id64 id);
    void toggle(Id64 id);
    void clear() { ids_.clear(); }

    // Without the objects that do not exist right now.
    std::vector<Id64> existing(const SceneObjects& scene) const;

private:
    std::vector<Id64> ids_;
};

// The objects without those that have an ancestor in the list, in tree order. Changing or copying these also covers the
// others, once.
std::vector<Id64> topmost(const SceneObjects& scene, std::span<const Id64> ids);

}  // namespace mutt::shepherd
