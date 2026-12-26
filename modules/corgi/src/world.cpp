#include "mutt/corgi/world.h"

#include <algorithm>
#include <format>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <tuple>
#include <utility>

#include "mutt/beagle/log.h"
#include "mutt/beagle/profiler.h"
#include "mutt/beagle/statistics.h"
#include "mutt/corgi/scene_service.h"
#include "prefab_file.h"
#include "scene_reader.h"

namespace mutt::corgi {
namespace {

// Changes made while structural changes are applied are applied as well, up to this many times.
constexpr int maximumRounds = 32;

}  // namespace

std::string_view phaseName(Phase phase) {
    constexpr std::string_view names[phaseCount] = {"Input",  "Start",     "FixedUpdate", "Physics",   "PhysicsEvents",
                                                    "Update", "Animation", "Camera",      "Structure", "Render"};
    return names[static_cast<std::size_t>(phase)];
}

namespace {

[[maybe_unused]] constexpr std::string_view phaseTimers[phaseCount] = {
    "corgi/phase/Input",         "corgi/phase/Start",  "corgi/phase/FixedUpdate", "corgi/phase/Physics",
    "corgi/phase/PhysicsEvents", "corgi/phase/Update", "corgi/phase/Animation",   "corgi/phase/Camera",
    "corgi/phase/Structure",     "corgi/phase/Render"};
[[maybe_unused]] constexpr std::string_view phaseNames[phaseCount] = {
    "Input", "Start", "Fixed update", "Physics", "Physics events", "Update", "Animation", "Camera", "Structure", "Render"};

}  // namespace

World::World(const collie::TypeRegistry& registry, labrador::AssetManager& assets, WorldMode mode)
    : registry_(registry), assets_(assets), mode_(mode), dispatcher_(*this), events_(*this, {}) {
    MUTT_ASSERT_MAIN_THREAD();
    MUTT_ASSERT_MSG(registry.isFinished(), "type registration must be finished before a world is created");
    scenes_.push_back(std::unique_ptr<Scene>(new Scene(*this, "")));
    scenes_.front()->live_ = true;
    scenes_.front()->loaded_->scene_ = scenes_.front().get();
    addService<SceneService>(*this);
}

JobSystem& World::jobs() const { return assets_.jobs(); }

World::~World() {
    if (sceneLoad_) {
        sceneLoad_->assets_->cancel();
        sceneLoad_->finish("the game ended");
        sceneLoad_.reset();
    }
    for (const auto& load : std::exchange(addedLoads_, {})) {
        load->assets_->cancel();
        load->finish("the game ended");
    }
    destroyAllScenes();
    for (auto& systems : systems_) {
        while (!systems.empty()) {
            systems.pop_back();
        }
    }
    while (!services_.empty()) {
        services_.pop_back();
    }
}

GameObject* World::find(Handle<GameObject> handle) const {
    GameObject* const* object = objects_.get(handle);
    return object ? *object : nullptr;
}

Component* World::find(Handle<Component> handle) const {
    Component* const* component = components_.get(handle);
    return component ? *component : nullptr;
}

collie::Reflected* World::findService(std::type_index type) const {
    const auto it = std::ranges::find(services_, type, &Service::type);
    return it != services_.end() ? it->object.get() : nullptr;
}

void World::insertSystem(std::unique_ptr<System> system) {
    auto& systems = systems_[static_cast<std::size_t>(system->phase())];
    const auto position = std::ranges::upper_bound(systems, system->order(), {}, [](const auto& s) { return s->order(); });
    systems.insert(position, std::move(system));
}

const std::vector<const collie::TypeInfo*>& World::typesDerivedFrom(std::type_index type) {
    const auto [it, isNew] = derivedTypes_.try_emplace(type);
    if (isNew) {
        const collie::TypeInfo* base = registry_.find(type);
        MUTT_ASSERT_MSG(base, "the component type is not registered");
        for (const auto& candidate : registry_.types()) {
            if (base && candidate->isA(*base)) {
                it->second.push_back(candidate.get());
            }
        }
    }
    return it->second;
}

// --- Creating and destroying ------------------------------------------------------------------------------------

GameObject* World::createObject(Scene& scene, std::string name, GameObject* parent) {
    MUTT_ASSERT_MAIN_THREAD();
    MUTT_ASSERT_MSG(!parent || &parent->scene() == &scene, "the parent belongs to another scene");
    const Handle<GameObject> handle = objects_.insert(nullptr);
    std::unique_ptr<GameObject> object(new GameObject(*this, scene, handle, std::move(name)));
    GameObject* raw = object.get();
    *objects_.get(handle) = raw;

    raw->parent_ = parent;
    if (parent) {
        raw->activeInHierarchy_ = parent->activeInHierarchy_;
        // A child of an object that is being destroyed goes with it.
        raw->destroyed_ = parent->destroyed_;
        parent->children_.push_back(std::move(object));
    } else {
        scene.roots_.push_back(std::move(object));
    }

    Transform& transform = raw->transform_;
    transform.type_ = registry_.find<Transform>();
    transform.fileId_ = Id64::random();
    transform.created_ = true;
    transform.creationIndex_ = nextCreationIndex_++;
    transform.handle_ = components_.insert(&transform);
    return raw;
}

void World::registerComponent(Component& component) {
    component.handle_ = components_.insert(&component);
    component.creationIndex_ = nextCreationIndex_++;
    Scene& scene = component.gameObject().scene();
    if (!scene.live_) {
        return;  // makeLive does the rest
    }
    structureChanged(component.gameObject());
    byType_[component.type_].push_back(&component);
    if (!isEditMode()) {
        pendingCreate_.push_back(component.handle_);
    }
}

void World::destroyObject(GameObject& object) {
    MUTT_ASSERT_MAIN_THREAD();
    if (object.destroyed_) {
        return;
    }
    forEachInTree(object, [](GameObject& o) { o.destroyed_ = true; });
    pendingDestroyObjects_.push_back(object.handle());
}

Result<void> World::destroyComponent(Component& component) {
    MUTT_ASSERT_MAIN_THREAD();
    const GameObject& object = component.gameObject();
    if (&component == &object.transform()) {
        return Error(ErrorCode::InvalidArgument,
                     std::format("the Transform of \"{}\" cannot be removed", object.name()));
    }
    if (component.isDestroyed()) {
        return {};
    }
    const auto satisfies = [](const Component& candidate, const collie::Requirement& requirement) {
        return !candidate.isDestroyed() && candidate.type_ && candidate.type_->isA(*requirement.type);
    };
    for (const auto& other : object.components_) {
        if (other.get() == &component || other->isDestroyed()) {
            continue;
        }
        for (const collie::Requirement& requirement : other->requirements()) {
            if (satisfies(component, requirement) &&
                std::ranges::none_of(object.components_, [&](const auto& candidate) {
                    return candidate.get() != &component && satisfies(*candidate, requirement);
                })) {
                return Error(ErrorCode::InvalidArgument,
                             std::format("the {} of \"{}\" cannot be removed, because its {} needs it",
                                         component.typeName(), object.name(), other->typeName()));
            }
        }
    }
    component.destroyed_ = true;
    pendingDestroyComponents_.push_back(component.handle_);
    return {};
}

void World::applyDestruction() {
    MUTT_ASSERT_MAIN_THREAD();
    MUTT_ASSERT_MSG(isEditMode(), "a running game frees objects in step 6 of the frame");
    runStructure();
}

void World::orderByTree() {
    MUTT_ASSERT_MAIN_THREAD();
    MUTT_ASSERT_MSG(isEditMode(), "the order of a running game must not change");
    for (const auto& root : scene().roots()) {
        forEachInTree(*root, [&](GameObject& object) {
            for (Component* component : object.allComponents()) {
                component->creationIndex_ = nextCreationIndex_++;
            }
        });
    }
    for (auto& [type, components] : byType_) {
        std::ranges::sort(components, {}, [](const Component* c) { return c->creationIndex(); });
    }
    ++structureRevision_;
}

namespace {

// Within a phase, components run by execution order, then by creation order.
template <class Order>
void sortForCallbacks(std::vector<Component*>& components, Order order) {
    std::ranges::sort(components, [&](const Component* a, const Component* b) {
        return std::tuple(order(a), a->creationIndex()) < std::tuple(order(b), b->creationIndex());
    });
}

}  // namespace

void World::refreshRunning(Component& component) {
    if (isEditMode() || !component.created_) {
        return;
    }
    const bool shouldRun = component.isActive();
    if (shouldRun == component.running_) {
        return;
    }
    component.running_ = shouldRun;
    structureChanged(component.gameObject());
    if (shouldRun) {
        if (!component.started_) {
            pendingStart_.push_back(component.handle_);
        }
        if (has(component.callbacks_, Callbacks::Enable)) {
            component.OnEnable();
        }
    } else if (has(component.callbacks_, Callbacks::Disable)) {
        component.OnDisable();
    }
}

void World::refreshRunning(GameObject& object) {
    if (isEditMode()) {
        return;
    }
    std::vector<Component*> components;
    forEachInTree(object, [&](GameObject& o) {
        for (const auto& component : o.components_) {
            components.push_back(component.get());
        }
    });
    sortForCallbacks(components, [](const Component* c) { return c->order_; });
    for (Component* component : components) {
        refreshRunning(*component);
    }
}

void World::createAll(std::vector<Component*> components) {
    for (Component* component : components) {
        component->order_ = component->executionOrder();
        component->callbacks_ = component->callbacks();
    }
    sortForCallbacks(components, [](const Component* c) { return c->order_; });
    for (Component* component : components) {
        // Destroyed by the OnCreate of another component, before its own ran.
        if (component->isDestroyed()) {
            continue;
        }
        component->created_ = true;
        if (has(component->callbacks_, Callbacks::FixedUpdate)) {
            fixedUpdates_.push_back(component);
            updatesSorted_ = false;
        }
        if (has(component->callbacks_, Callbacks::Update)) {
            updates_.push_back(component);
            updatesSorted_ = false;
        }
        if (has(component->callbacks_, Callbacks::Create)) {
            component->OnCreate();
        }
    }
    for (Component* component : components) {
        refreshRunning(*component);
    }
}

void World::finishComponent(Component& component) {
    if (!component.created_ || component.removed_) {
        return;
    }
    if (component.running_) {
        component.running_ = false;
        if (has(component.callbacks_, Callbacks::Disable)) {
            component.OnDisable();
        }
    }
    component.created_ = false;
    if (has(component.callbacks_, Callbacks::Destroy)) {
        component.OnDestroy();
    }
    component.lifetime_.reset();
}

void World::restart(std::span<Component* const> components, const std::function<void(Component&)>& change) {
    MUTT_ASSERT_MAIN_THREAD();
    MUTT_ASSERT_MSG(!isEditMode(), "nothing runs in a scene that is being edited");
    std::vector<Component*> running;
    for (Component* component : components) {
        if (component->created_) {
            running.push_back(component);
        }
    }
    sortForCallbacks(running, [](const Component* c) { return c->order_; });
    for (Component* component : running) {
        finishComponent(*component);
        component->started_ = false;
        const Handle<Component> handle = component->handle_;
        events_.cancelAll(handle);
        objects_.forEach([&](Handle<GameObject>, GameObject* object) { object->events_.cancelAll(handle); });
    }
    const auto isRestarted = [&](const Component* component) {
        return std::ranges::find(running, component) != running.end();
    };
    std::erase_if(updates_, isRestarted);
    std::erase_if(fixedUpdates_, isRestarted);
    for (Component* component : components) {
        change(*component);
    }
    createAll(std::move(running));
}

void World::finishTree(GameObject& root) {
    // Callbacks may add children, which never ran and need no callbacks.
    for (std::size_t i = 0; i < root.children_.size(); ++i) {
        finishTree(*root.children_[i]);
    }
    std::vector<Component*> components;
    for (const auto& component : root.components_) {
        components.push_back(component.get());
    }
    sortForCallbacks(components, [](const Component* c) { return c->order_; });
    for (Component* component : components) {
        finishComponent(*component);
    }
}

void World::release(std::vector<std::unique_ptr<GameObject>> objects,
                    std::vector<std::unique_ptr<Component>> components) {
    if (objects.empty() && components.empty()) {
        return;
    }
    ++structureRevision_;
    std::vector<const collie::TypeInfo*> types;
    const auto forget = [&](Component& component) {
        component.removed_ = true;
        components_.erase(component.handle_);
        types.push_back(component.type_);
    };
    for (const auto& component : components) {
        forget(*component);
    }
    for (const auto& root : objects) {
        forEachInTree(*root, [&](GameObject& object) {
            objects_.erase(object.handle());
            components_.erase(object.transform_.handle_);
            for (const auto& component : object.components_) {
                forget(*component);
            }
        });
    }
    std::ranges::sort(types);
    const auto duplicates = std::ranges::unique(types);
    types.erase(duplicates.begin(), duplicates.end());
    const auto isRemoved = [](const Component* component) { return component->removed_; };
    for (const collie::TypeInfo* type : types) {
        if (const auto it = byType_.find(type); it != byType_.end()) {
            std::erase_if(it->second, isRemoved);
        }
    }
    std::erase_if(updates_, isRemoved);
    std::erase_if(fixedUpdates_, isRemoved);
    // The memory is freed here, once nothing refers to it any more.
}

void World::destroyAll(Scene& scene) {
    for (const auto& root : scene.roots_) {
        forEachInTree(*root, [](GameObject& object) { object.destroyed_ = true; });
    }
    if (!isEditMode() && scene.live_) {
        for (std::size_t i = 0; i < scene.roots_.size(); ++i) {
            finishTree(*scene.roots_[i]);
        }
    }
    release(std::exchange(scene.roots_, {}), {});
}

void World::destroyAllScenes() {
    // An OnDestroy may create objects in a scene that has ended already. They never run, so there are none after that.
    while (std::ranges::any_of(scenes_, [](const auto& scene) { return !scene->roots_.empty(); })) {
        for (const auto& scene : scenes_) {
            destroyAll(*scene);
        }
    }
}

void World::structureChanged(GameObject& object) {
    GameObject* top = &object;
    while (top->parent_) {
        top = top->parent_;
    }
    top->treeRevision_ = ++structureRevision_;
}

// --- Scenes -----------------------------------------------------------------------------------------------------

void World::addMissingRequirements(GameObject& root) {
    forEachInTree(root, [](GameObject& object) {
        // New components are added at the end, and are complete already.
        const std::size_t count = object.components_.size();
        for (std::size_t i = 0; i < count; ++i) {
            const Component& component = *object.components_[i];
            for (const Component* added : object.addRequirements(component.requirements())) {
                MUTT_LOG_WARN("corgi", "the {} of \"{}\" needs a {}, which is not in the file. It was added",
                              component.typeName(), object.name(), added->typeName());
            }
        }
    });
}

void World::makeLive(Scene& scene, std::span<GameObject* const> roots) {
    for (GameObject* root : roots) {
        addMissingRequirements(*root);
    }
    scene.live_ = true;
    ++structureRevision_;
    std::vector<Component*> components;
    for (GameObject* root : roots) {
        structureChanged(*root);
        forEachInTree(*root, [&](GameObject& object) {
            for (const auto& component : object.components_) {
                components.push_back(component.get());
            }
        });
    }
    for (Component* component : components) {
        byType_[component->type_].push_back(component);
    }
    if (!isEditMode()) {
        createAll(std::move(components));
    }
}

Result<std::unique_ptr<Scene>> World::readScene(const collie::Object& file, const std::string& path,
                                                std::shared_ptr<LoadedScene> loaded) {
    std::unique_ptr<Scene> scene(new Scene(*this, path, std::move(loaded)));
    if (auto result = SceneReader(*scene).read(file); !result) {
        destroyAll(*scene);
        return std::move(result).error().withContext("could not load the scene " + path);
    }
    return scene;
}

void World::keepPersistent(Scene& from, Scene& to) {
    std::vector<std::unique_ptr<GameObject>> kept;
    for (auto& root : from.roots_) {
        if (root->persistent_ && !root->destroyed_) {
            forEachInTree(*root, [&](GameObject& object) { object.scene_ = &to; });
            kept.push_back(std::move(root));
        }
    }
    std::erase(from.roots_, nullptr);
    to.roots_.insert(to.roots_.begin(), std::make_move_iterator(kept.begin()), std::make_move_iterator(kept.end()));
}

Result<void> World::replaceScene(const collie::Object& file, const std::string& path) {
    MUTT_ASSERT_MAIN_THREAD();
    // The new scene is complete before the old ones are touched, so a failure keeps them.
    MUTT_TRY_ASSIGN(std::unique_ptr<Scene> scene, readScene(file, path, nullptr));
    std::vector<GameObject*> fresh;
    for (const auto& root : scene->roots_) {
        fresh.push_back(root.get());
    }
    if (!isEditMode()) {
        // Persistent objects move to the new scene, where they come first and keep their order.
        for (const auto& old : std::views::reverse(scenes_)) {
            keepPersistent(*old, *scene);
        }
        // An OnDestroy can give them new components and children, which have to be registered.
        for (GameObject* root : fresh) {
            addMissingRequirements(*root);
        }
        scene->live_ = true;
    }
    destroyAllScenes();
    scenes_.clear();
    scenes_.push_back(std::move(scene));
    pendingUnloads_.clear();
    ++sceneChanges_;
    Scene& current = *scenes_.front();
    current.loaded_->scene_ = &current;
    makeLive(current, fresh);
    return {};
}

Result<void> World::addScene(const std::shared_ptr<LoadedScene>& loaded) {
    const std::string& path = loaded->path_;
    const auto asset = assets_.load<SceneAsset>(path);
    if (!asset) {
        return Error(ErrorCode::NotFound, "could not load the scene " + path);
    }
    MUTT_TRY_ASSIGN(std::unique_ptr<Scene> read, readScene(asset->file, path, loaded));
    std::vector<GameObject*> fresh;
    for (const auto& root : read->roots_) {
        fresh.push_back(root.get());
    }
    Scene& scene = *read;
    scenes_.push_back(std::move(read));
    loaded->scene_ = &scene;
    makeLive(scene, fresh);
    return {};
}

Result<void> World::unloadScene(LoadedScene& loaded) {
    MUTT_ASSERT_MAIN_THREAD();
    if (loaded.unloading_) {
        return {};
    }
    if (std::ranges::count_if(scenes_, [](const auto& scene) { return !scene->loaded_->unloading_; }) <= 1) {
        return Error(ErrorCode::Unavailable, "the last scene cannot be unloaded. Load another one in its place");
    }
    loaded.unloading_ = true;
    pendingUnloads_.push_back(loaded.scene_->loaded_);
    return {};
}

GameObject* World::findByName(std::string_view name) const {
    for (const auto& scene : scenes_) {
        if (GameObject* object = scene->find(name)) {
            return object;
        }
    }
    return nullptr;
}

GameObject* World::findPersistent(Id64 id, const std::string& path) const {
    if (isEditMode() || path.empty()) {
        return nullptr;
    }
    for (const auto& scene : scenes_) {
        for (const auto& root : scene->roots_) {
            if (root->persistent_ && !root->destroyed_ && root->fileId_ == id && root->origin_ == path) {
                return root.get();
            }
        }
    }
    return nullptr;
}

Result<GameObject*> World::instantiate(const std::string& path, const InstanceOptions& options) {
    MUTT_ASSERT_MAIN_THREAD();
    const auto prefab = assets_.load<PrefabAsset>(path);
    if (!prefab) {
        return Error(ErrorCode::NotFound, "could not load the prefab " + path);
    }
    if (options.parent && options.parent->isDestroyed()) {
        return Error(ErrorCode::InvalidArgument, "the parent of the new object is being destroyed");
    }
    Scene& target = options.parent ? options.parent->scene() : options.scene ? *options.scene : scene();
    auto result = SceneReader(target).instantiate(prefab, options);
    if (!result) {
        return std::move(result).error().withContext("could not create an instance of " + path);
    }
    addMissingRequirements(**result);
    return result;
}

Result<void> World::loadScene(const std::string& path) {
    auto asset = assets_.load<SceneAsset>(path);
    if (!asset) {
        return Error(ErrorCode::NotFound, "could not load the scene " + path);
    }
    auto result = replaceScene(asset->file, path);
    asset = {};
    assets_.collect();
    return result;
}

Result<void> World::loadSceneText(std::string_view text, const std::string& path) {
    auto file = collie::parseFile(text, "mutt.scene", sceneVersion, &registry_.migrations());
    if (!file) {
        return std::move(file).error().withContext("could not load the scene " + path);
    }
    auto result = replaceScene(*file, path);
    assets_.collect();
    return result;
}

Result<void> World::loadPrefabText(std::string_view text, const std::string& path) {
    MUTT_ASSERT_MSG(isEditMode(), "a prefab is not a scene during play");
    const auto file = [&]() -> Result<collie::Object> {
        MUTT_TRY_ASSIGN(collie::Object data,
                        collie::parseFile(text, "mutt.prefab", sceneVersion, &registry_.migrations()));
        MUTT_TRY(checkPrefabFile(data));
        return data;
    }();
    if (!file) {
        return Error(file.error()).withContext("could not load the prefab " + path);
    }
    auto result = replaceScene(*file, path);
    assets_.collect();
    return result;
}

void World::requestScene(const std::string& path) {
    MUTT_ASSERT_MAIN_THREAD();
    if (!requestedScene_.empty() && requestedScene_ != path) {
        MUTT_LOG_WARN("corgi", "the scene {} was requested, but {} replaces it in the same frame", requestedScene_, path);
    }
    requestedScene_ = path;
    cancelSceneLoad(path);
    cancelAdditions(path, nullptr);
}

std::shared_ptr<LoadedScene> World::requestAddedScene(const std::string& path) {
    MUTT_ASSERT_MAIN_THREAD();
    return requestedAdditions_.emplace_back(std::make_shared<LoadedScene>(path));
}

std::shared_ptr<SceneLoad> World::addSceneAsync(const std::string& path, bool activate) {
    MUTT_ASSERT_MAIN_THREAD();
    auto load = std::make_shared<SceneLoad>(path, activate, std::make_shared<LoadedScene>(path));
    load->assets_ = assets_.loadAsync(std::span(&path, 1));
    if (sceneLoad_ && sceneLoad_->activated_) {
        load->after_ = sceneLoad_;
    }
    return addedLoads_.emplace_back(std::move(load));
}

std::shared_ptr<SceneLoad> World::loadSceneAsync(const std::string& path, bool activate) {
    MUTT_ASSERT_MAIN_THREAD();
    cancelSceneLoad(path);
    sceneLoad_ = std::make_shared<SceneLoad>(path, activate);
    sceneLoad_->assets_ = assets_.loadAsync(std::span(&path, 1));
    return sceneLoad_;
}

void World::cancelSceneLoad(const std::string& next) {
    if (sceneLoad_) {
        sceneLoad_->assets_->cancel();
        sceneLoad_->finish(std::format("the load of {} was cancelled by a load of {}", sceneLoad_->path_, next));
        sceneLoad_.reset();
    }
}

void World::cancelAdditions(const std::string& next, const SceneLoad* change) {
    const auto reason = [&](const std::string& path) {
        return std::format("the load of {} was cancelled by a load of {}", path, next);
    };
    if (!change) {
        for (const auto& loaded : std::exchange(requestedAdditions_, {})) {
            loaded->error_ = reason(loaded->path_);
        }
    }
    std::erase_if(addedLoads_, [&](const auto& load) {
        if (change && load->after_.get() == change) {
            return false;
        }
        load->assets_->cancel();
        load->finish(reason(load->path_));
        return true;
    });
}

void World::updateLoading() {
    assets_.updateLoading();
    // Returns whether the load failed.
    const auto update = [&](SceneLoad& load) {
        if (load.ready_ || !load.assets_->isReady()) {
            return false;
        }
        // Other assets can fail. The scene then shows placeholders, as always.
        if (assets_.load<SceneAsset>(load.path_)) {
            load.ready_ = true;
            return false;
        }
        const auto& errors = load.assets_->errors();
        load.finish(errors.empty() ? "could not load the scene " + load.path_ : errors.front());
        return true;
    };
    if (sceneLoad_ && update(*sceneLoad_)) {
        sceneLoad_.reset();
    }
    std::erase_if(addedLoads_, [&](const auto& load) { return update(*load); });
}

// --- Phases -----------------------------------------------------------------------------------------------------

void World::setSuspended(bool suspended) {
    if (suspended == suspended_) {
        return;
    }
    suspended_ = suspended;
    for (const auto& phase : systems_) {
        for (const auto& system : phase) {
            system->onSuspended(*this, suspended);
        }
    }
}

void World::runPhase(Phase phase, const FrameTime& time) {
    MUTT_ASSERT_MAIN_THREAD();
    MUTT_STAT_TIME(phaseTimers[static_cast<std::size_t>(phase)]);
    MUTT_PROFILE_SCOPE_AS(Phase, phaseNames[static_cast<std::size_t>(phase)]);
    phase_ = phase;
    time_ = time;
    if (observer_) {
        observer_(phase);
    }
    if (!isEditMode()) {
        switch (phase) {
            case Phase::Start: runStart(); break;
            case Phase::FixedUpdate: runFixedUpdate(time.fixedDelta); break;
            case Phase::Update: runUpdate(time); break;
            default: break;
        }
    }
    if (phase == Phase::Structure) {
        runStructure();
        MUTT_STAT_LEVEL("corgi/objects", objects_.size());
        MUTT_STAT_LEVEL("corgi/components", components_.size());
    }
    for (const auto& system : systems_[static_cast<std::size_t>(phase)]) {
        if (!isEditMode() || system->runsInEditMode()) {
            [[maybe_unused]] const System& running = *system;
            MUTT_PROFILE_SCOPE_AS(System, beagle::plainTypeName(typeid(running)));
            system->run(*this, time);
        }
    }
    if (phase == Phase::Render) {
        debugDraw_.clear();
    }
}

void World::runStart() {
    std::vector<Component*> components;
    for (const Handle<Component> handle : std::exchange(pendingStart_, {})) {
        if (Component* component = find(handle)) {
            components.push_back(component);
        }
    }
    sortForCallbacks(components, [](const Component* c) { return c->order_; });
    for (Component* component : components) {
        // One that was disabled again waits until it is enabled the next time.
        if (component->started_ || !component->running_ || !component->isActive()) {
            continue;
        }
        component->started_ = true;
        if (has(component->callbacks_, Callbacks::Start)) {
            component->OnStart();
        }
    }
}

void World::sortUpdates() {
    if (!updatesSorted_) {
        sortForCallbacks(fixedUpdates_, [](const Component* c) { return c->order_; });
        sortForCallbacks(updates_, [](const Component* c) { return c->order_; });
        updatesSorted_ = true;
    }
}

void World::runFixedUpdate(float delta) {
    sortUpdates();
    for (Component* component : fixedUpdates_) {
        if (component->started_ && component->isActive()) {
            component->OnFixedUpdate(delta);
        }
    }
}

void World::runUpdate(const FrameTime& time) {
    sortUpdates();
    for (Component* component : updates_) {
        if (!component->started_ || !component->isActive()) {
            continue;
        }
        if (!time.paused) {
            component->OnUpdate(time.delta);
        } else if (component->gameObject().runsWhilePaused()) {
            component->OnUpdate(time.unscaledDelta);
        }
    }
}

bool World::applySceneRequests() {
    if (!pendingUnloads_.empty()) {
        for (const auto& loaded : std::exchange(pendingUnloads_, {})) {
            const auto it = std::ranges::find(scenes_, loaded->scene_, &std::unique_ptr<Scene>::get);
            const std::unique_ptr<Scene> scene = std::move(*it);
            scenes_.erase(it);
            keepPersistent(*scene, *scenes_.front());
            destroyAll(*scene);
        }
        assets_.collect();
        return true;
    }
    const auto keepOnFailure = [](const Result<void>& result) -> std::optional<std::string> {
        if (result) {
            return std::nullopt;
        }
        MUTT_LOG_ERROR("corgi", "{}. The current scene is kept", result.error().text());
        return result.error().text();
    };
    if (!requestedScene_.empty()) {
        keepOnFailure(loadScene(std::exchange(requestedScene_, {})));
        return true;
    }
    if (sceneLoad_ && sceneLoad_->ready_ && sceneLoad_->activated_) {
        const std::shared_ptr<SceneLoad> load = std::exchange(sceneLoad_, nullptr);
        auto error = keepOnFailure(loadScene(load->path_));
        if (!error) {
            cancelAdditions(load->path_, load.get());
        }
        load->finish(std::move(error));
        return true;
    }
    const auto add = [&](const std::shared_ptr<LoadedScene>& loaded) -> std::optional<std::string> {
        // It was unloaded before it appeared.
        return loaded->unloading_ ? std::nullopt : keepOnFailure(addScene(loaded));
    };
    if (!requestedAdditions_.empty()) {
        for (const auto& loaded : std::exchange(requestedAdditions_, {})) {
            loaded->error_ = add(loaded);
        }
        return true;
    }
    const auto ready = std::ranges::find_if(addedLoads_, [&](const auto& load) {
        const bool waits = load->after_ && load->after_ == sceneLoad_;
        return (load->ready_ && load->activated_ && !waits) || load->added_->unloading_;
    });
    if (ready == addedLoads_.end()) {
        return false;
    }
    const std::shared_ptr<SceneLoad> load = std::move(*ready);
    addedLoads_.erase(ready);
    if (load->added_->unloading_) {
        load->assets_->cancel();
        load->finish("the scene was unloaded before it appeared");
    } else {
        load->finish(add(load->added_));
    }
    return true;
}

bool World::applyRound() {
    if (pendingCreate_.empty() && pendingDestroyObjects_.empty() && pendingDestroyComponents_.empty()) {
        return applySceneRequests();
    }

    std::vector<Component*> created;
    for (const Handle<Component> handle : std::exchange(pendingCreate_, {})) {
        if (Component* component = find(handle); component && !component->isDestroyed()) {
            created.push_back(component);
        }
    }
    createAll(std::move(created));

    std::vector<std::unique_ptr<GameObject>> objects;
    std::vector<std::unique_ptr<Component>> components;
    for (const Handle<Component> handle : std::exchange(pendingDestroyComponents_, {})) {
        Component* component = find(handle);
        // Components of a destroyed object are handled with the object.
        if (!component || component->gameObject().isDestroyed()) {
            continue;
        }
        finishComponent(*component);
        structureChanged(component->gameObject());
        auto& siblings = component->gameObject().components_;
        const auto it = std::ranges::find(siblings, component, &std::unique_ptr<Component>::get);
        components.push_back(std::move(*it));
        siblings.erase(it);
    }
    for (const Handle<GameObject> handle : std::exchange(pendingDestroyObjects_, {})) {
        GameObject* object = find(handle);
        // A child that was destroyed before its parent is handled with the parent.
        if (!object || (object->parent() && object->parent()->isDestroyed())) {
            continue;
        }
        finishTree(*object);
        structureChanged(*object);
        auto& siblings = object->parent() ? object->parent()->children_ : object->scene().roots_;
        const auto it = std::ranges::find(siblings, object, &std::unique_ptr<GameObject>::get);
        objects.push_back(std::move(*it));
        siblings.erase(it);
    }
    release(std::move(objects), std::move(components));
    return true;
}

void World::runStructure() {
    for (int round = 0; round < maximumRounds; ++round) {
        if (!applyRound()) {
            return;
        }
    }
    const std::size_t left =
        pendingCreate_.size() + pendingDestroyObjects_.size() + pendingDestroyComponents_.size();
    if (left != 0 || !requestedScene_.empty()) {
        MUTT_LOG_ERROR("corgi",
                       "objects keep creating or destroying others. {} changes wait for the next frame. An OnCreate, "
                       "OnEnable, OnDisable, or OnDestroy probably causes itself to run again",
                       left);
    }
}

}  // namespace mutt::corgi
