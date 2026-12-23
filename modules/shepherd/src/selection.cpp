#include "mutt/shepherd/selection.h"

#include <algorithm>
#include <unordered_set>

namespace mutt::shepherd {

using corgi::GameObject;

bool Selection::contains(Id64 id) const {
    return std::ranges::find(ids_, id) != ids_.end();
}

void Selection::set(std::vector<Id64> ids) {
    ids_.clear();
    for (const Id64 id : ids) {
        add(id);
    }
}

void Selection::add(Id64 id) {
    remove(id);
    ids_.push_back(id);
}

void Selection::remove(Id64 id) {
    std::erase(ids_, id);
}

void Selection::toggle(Id64 id) {
    if (contains(id)) {
        remove(id);
    } else {
        add(id);
    }
}

std::vector<Id64> Selection::existing(const Document& document) const {
    std::vector<Id64> result = ids_;
    std::erase_if(result, [&](Id64 id) { return !document.find(id); });
    return result;
}

std::vector<Id64> topmost(const Document& document, std::span<const Id64> ids) {
    const std::unordered_set<Id64> wanted(ids.begin(), ids.end());
    std::vector<Id64> result;
    const auto visit = [&](const auto& self, const GameObject& object) -> void {
        if (wanted.contains(object.fileId())) {
            result.push_back(object.fileId());
            return;
        }
        for (const auto& child : object.children()) {
            self(self, *child);
        }
    };
    for (const auto& root : document.scene().roots()) {
        visit(visit, *root);
    }
    return result;
}

}  // namespace mutt::shepherd
