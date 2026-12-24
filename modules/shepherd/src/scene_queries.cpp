#include "mutt/shepherd/scene_queries.h"

#include <algorithm>
#include <unordered_set>

#include "mutt/boxer/collider.h"
#include "mutt/dalmatian/camera.h"
#include "mutt/dalmatian/rendering_service.h"
#include "mutt/husky/script.h"
#include "mutt/papillon/layout.h"

namespace mutt::shepherd {
namespace {

using corgi::GameObject;

dalmatian::RenderingService& rendering(const SceneObjects& scene) {
    return *scene.world().service<dalmatian::RenderingService>();
}

IconKind kindOf(const GameObject& object) {
    return object.hasComponent<dalmatian::Camera>() ? IconKind::Camera
           : object.hasComponent<boxer::Collider>() ? IconKind::Collider
           : object.hasComponent<husky::Script>()   ? IconKind::Script
                                                    : IconKind::Empty;
}

void add(std::vector<Id64>& list, Id64 id) {
    if (std::ranges::find(list, id) == list.end()) {
        list.push_back(id);
    }
}

std::vector<Id64> query(const SceneObjects& scene, const Rect& area, const PickOptions& options, bool circle) {
    std::vector<Id64> result;
    if (options.iconRadius) {
        const float radius = *options.iconRadius;
        const Rect around{area.x - radius, area.y - radius, area.width + 2 * radius, area.height + 2 * radius};
        const std::vector<SceneIcon> icons = sceneIcons(scene, around);
        for (auto it = icons.rbegin(); it != icons.rend(); ++it) {
            if (!circle || distance(it->position, area.min()) <= radius) {
                add(result, it->id);
            }
        }
    }
    for (const auto handle : rendering(scene).drawnIn(area)) {
        if (const GameObject* object = scene.world().find(handle)) {
            add(result, object->fileId());
        }
    }
    return result;
}

}  // namespace

std::vector<SceneIcon> sceneIcons(const SceneObjects& scene, const Rect& area) {
    std::unordered_set<Id64> drawn;
    for (const auto handle : rendering(scene).drawnIn(area)) {
        if (const GameObject* object = scene.world().find(handle)) {
            drawn.insert(object->fileId());
        }
    }
    std::vector<SceneIcon> icons;
    for (const auto& loaded : scene.world().scenes()) {
        for (const auto& root : loaded->roots()) {
            forEachInTree(*root, [&](const GameObject& object) {
                const Vec2 position = object.transform().worldPosition();
                // An element of a canvas is not in the world.
                if (object.activeInHierarchy() && !object.hasComponent<papillon::UIRect>() && area.contains(position) &&
                    !drawn.contains(object.fileId())) {
                    icons.push_back({object.fileId(), position, kindOf(object)});
                }
            });
        }
    }
    return icons;
}

std::vector<Id64> objectsAt(const SceneObjects& scene, Vec2 point, const PickOptions& options) {
    return query(scene, {point.x, point.y, 0, 0}, options, true);
}

std::vector<Id64> objectsIn(const SceneObjects& scene, const Rect& area, const PickOptions& options) {
    return query(scene, area, options, false);
}

Id64 nextUnder(std::span<const Id64> objects, Id64 current) {
    if (objects.empty()) {
        return {};
    }
    const auto it = std::ranges::find(objects, current);
    return it == objects.end() || it + 1 == objects.end() ? objects.front() : *(it + 1);
}

std::optional<Rect> boundsOf(const SceneObjects& scene, std::span<const Id64> ids) {
    std::vector<Handle<GameObject>> handles;
    std::vector<Vec2> points;
    for (const Id64 id : ids) {
        if (GameObject* object = scene.find(id)) {
            forEachInTree(*object, [&](GameObject& item) {
                handles.push_back(item.handle());
                if (&item == object) {
                    points.push_back(item.transform().worldPosition());
                }
            });
        }
    }
    if (points.empty()) {
        return std::nullopt;
    }
    if (const auto drawn = rendering(scene).drawnBounds(handles)) {
        if (points.size() == 1) {
            return drawn;  // the position can be far away from what is drawn
        }
        points.push_back(drawn->min());
        points.push_back(drawn->max());
    }
    Vec2 low = points.front();
    Vec2 high = low;
    for (const Vec2 point : points) {
        low = {std::min(low.x, point.x), std::min(low.y, point.y)};
        high = {std::max(high.x, point.x), std::max(high.y, point.y)};
    }
    return Rect{low.x, low.y, high.x - low.x, high.y - low.y};
}

}  // namespace mutt::shepherd
