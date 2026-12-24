#include "mutt/dalmatian/sort_group.h"

#include "mutt/corgi/game_object.h"

namespace mutt::dalmatian {

const SortGroup* SortGroup::of(const corgi::Component& component) {
    const SortGroup* found = nullptr;
    for (const corgi::GameObject* object = &component.gameObject(); object; object = object->parent()) {
        const auto* group = object->getComponent<SortGroup>();
        found = group && group->isActive() ? group : found;
    }
    return found;
}

}  // namespace mutt::dalmatian
