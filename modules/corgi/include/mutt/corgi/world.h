#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>

#include "mutt/basenji/handle.h"
#include "mutt/beagle/debug_draw.h"
#include "mutt/collie/registry.h"
#include "mutt/corgi/component.h"
#include "mutt/corgi/events.h"
#include "mutt/corgi/scene.h"
#include "mutt/corgi/scene_load.h"
#include "mutt/labrador/asset_manager.h"

namespace mutt::corgi {

// In the order in which they run within a frame. See docs/specs/mutt.md §2.2 and §3.
enum class Phase {
    Input, Start, FixedUpdate, Physics, PhysicsEvents, Update, Animation, Camera, Structure, Render,
};
inline constexpr std::size_t phaseCount = 10;
std::string_view phaseName(Phase phase);

struct FrameTime {
    float delta = 0.0f;          // since the last frame, after time scaling. 0 during a pause
    float unscaledDelta = 0.0f;  // the same without scaling or pausing
    float fixedDelta = 1.0f / 60.0f;
    float alpha = 1.0f;          // position between the last two fixed steps, fixed once step 3 ends
    bool paused = false;         // only objects marked runWhilePaused update

    // The time that passes for an object: nothing for most objects during a pause.
    float deltaFor(const GameObject& object) const {
        return paused ? (object.runsWhilePaused() ? unscaledDelta : 0.0f) : delta;
    }
};

// Per-world code that runs in one phase of the frame.
class System {
public:
    virtual ~System() = default;
    virtual Phase phase() const = 0;
    // Lower runs first. Systems with the same order run in the order in which they were added.
    virtual int order() const { return 0; }
    // Whether it runs while the world is only shown in the editor.
    virtual bool runsInEditMode() const { return false; }
    virtual void run(World& world, const FrameTime& time) = 0;
    // The frames stop, or go on again, because of the editor's pause button. For what goes on without them.
    virtual void onSuspended(World&, bool) {}
};

enum class WorldMode { Play, Edit };

struct InstanceOptions {
    Vec2 position{};  // in the parent
    float rotation = 0.0f;
    GameObject* parent = nullptr;
    Scene* scene = nullptr;  // where an object without a parent belongs. The main scene by default
    std::optional<std::string> name{};  // that of the prefab's root if empty
};

// One running instance of a game: its scenes, systems, and services. See docs/specs/mutt.md §2.1.
class World final {
public:
    World(const collie::TypeRegistry& registry, labrador::AssetManager& assets, WorldMode mode = WorldMode::Play);
    // Runs OnDisable and OnDestroy for everything that is left.
    ~World();
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    const collie::TypeRegistry& registry() const { return registry_; }
    labrador::AssetManager& assets() const { return assets_; }
    // For calculations in the background.
    JobSystem& jobs() const;
    // In edit mode, no lifecycle callback is ever called (DEC-042).
    bool isEditMode() const { return mode_ == WorldMode::Edit; }

    // --- Scenes ---

    // The main scene, which is always present. Code that needs an object's scene should ask the object.
    Scene& scene() const { return *scenes_.front(); }
    // The main scene first, then the others in the order in which they were loaded.
    std::span<const std::unique_ptr<Scene>> scenes() const { return scenes_; }
    // The first object with this name, in tree order, in the order of the scenes.
    GameObject* findByName(std::string_view name) const;
    // Changes when all scenes are replaced, and not when one is added or unloaded.
    std::uint64_t sceneChanges() const { return sceneChanges_; }
    // Replaces all scenes at once, so it must not be called from a callback. If the new one cannot be loaded, the current one is kept.
    Result<void> loadScene(const std::string& path);
    // The same with the text of a file, for tests and tools. The path is used in messages only.
    Result<void> loadSceneText(std::string_view text, const std::string& path);
    // Edit mode only. Shows the content of a prefab file as if it were a scene.
    Result<void> loadPrefabText(std::string_view text, const std::string& path);
    // Changes scene in step 6 of the frame. The last request in a frame wins.
    void requestScene(const std::string& path);
    // Loads a scene in step 6 of the frame and keeps the others. A request to change scene cancels the ones before it.
    std::shared_ptr<LoadedScene> requestAddedScene(const std::string& path);

    // Loads a scene and its assets in the background, and changes to it in step 6 once it is ready and activated.
    // Another request to change scene cancels it.
    std::shared_ptr<SceneLoad> loadSceneAsync(const std::string& path, bool activate = true);
    // The same for a scene that is added to the others. Several can load at the same time. One that is requested after a
    // change of scene that activates itself waits for it, so the result does not depend on which is ready first.
    std::shared_ptr<SceneLoad> addSceneAsync(const std::string& path, bool activate = true);
    // Hands out the results of background work, at the start of every frame.
    void updateLoading();

    // --- Objects ---

    // Creates an instance of a prefab, with its descendants. During play, OnCreate runs in step 6 of the frame, so
    // properties can be set first.
    Result<GameObject*> instantiate(const std::string& path, const InstanceOptions& options = {});

    // nullptr if the object is gone.
    GameObject* find(Handle<GameObject> handle) const;
    Component* find(Handle<Component> handle) const;
    std::size_t objectCount() const { return objects_.size(); }
    std::size_t componentCount() const { return components_.size(); }
    // Changes whenever a component may have started or stopped being active, or an object got another parent or
    // place among its siblings, so that systems can skip work.
    std::uint64_t structureRevision() const { return structureRevision_; }

    // Calls the function for every active component of a type or a type derived from it. For each exact type, in creation
    // order. Systems use this instead of keeping lists, so that they also work in edit mode.
    template <class T, class Function>
    void each(Function&& function) {
        for (const collie::TypeInfo* type : typesDerivedFrom(typeid(T))) {
            const auto it = byType_.find(type);
            if (it == byType_.end()) {
                continue;
            }
            // Indices stay valid if the function adds a component.
            for (std::size_t i = 0; i < it->second.size(); ++i) {
                Component* component = it->second[i];
                if (component->isActive()) {
                    function(static_cast<T&>(*component));
                }
            }
        }
    }

    // Calls the function for every component, also for inactive ones. It must not add or remove any.
    template <class Function>
    void forEachComponent(Function&& function) {
        components_.forEach([&](Handle<Component>, Component* component) { function(*component); });
    }

    // Edit mode only. Frees everything that was destroyed. In play mode, this happens in step 6 of the frame.
    void applyDestruction();
    // Edit mode only. Elements that are otherwise equal are drawn in creation order, which is tree order in a scene that
    // was just loaded. After objects were moved or restored, this makes the edited scene look the same.
    void orderByTree();

    // Play mode, between frames. Runs OnDisable and OnDestroy, ends the subscriptions, calls the function, and then runs
    // OnCreate and OnEnable again. OnStart follows in the next frame. The function can change how the component behaves,
    // such as its script. A component that has not run yet only gets the function.
    void restart(std::span<Component* const> components, const std::function<void(Component&)>& change);

    // --- Events ---

    EventChannel& events() { return events_; }
    EventDispatcher& eventDispatcher() { return dispatcher_; }

    // --- Systems and services ---

    // Services are destroyed in reverse order, after every object.
    template <class T, class... A>
    T& addService(A&&... arguments) {
        auto service = std::make_unique<T>(std::forward<A>(arguments)...);
        T& reference = *service;
        services_.push_back({typeid(T), std::move(service)});
        return reference;
    }
    // nullptr if the world has no such service.
    template <class T>
    T* service() const {
        return static_cast<T*>(findService(typeid(T)));
    }
    collie::Reflected* findService(std::type_index type) const;

    template <class T, class... A>
    T& addSystem(A&&... arguments) {
        auto system = std::make_unique<T>(std::forward<A>(arguments)...);
        T& reference = *system;
        insertSystem(std::move(system));
        return reference;
    }

    beagle::DebugDraw& debugDraw() { return debugDraw_; }

    // --- Running, used by Greyhound ---

    // Runs the world's own work for a phase, such as OnUpdate, and then its systems.
    void runPhase(Phase phase, const FrameTime& time);
    Phase currentPhase() const { return phase_; }
    // Tells the systems, if this is a change.
    void setSuspended(bool suspended);
    // The time of the frame that is running, or of the last one.
    const FrameTime& frameTime() const { return time_; }
    // Called at the start of every phase, for tests.
    void setPhaseObserver(std::function<void(Phase)> observer) { observer_ = std::move(observer); }

private:
    friend class Component;
    friend class GameObject;
    friend class LoadedScene;
    friend class Scene;
    friend struct PrefabEdits;
    friend struct SceneReader;
    friend struct SceneWriter;

    struct Service {
        std::type_index type;
        std::unique_ptr<collie::Reflected> object;
    };

    GameObject* createObject(Scene& scene, std::string name, GameObject* parent);
    void registerComponent(Component& component);
    // Raises the revision of the world and that of the tree with this object.
    void structureChanged(GameObject& object);
    void destroyAllScenes();
    void destroyObject(GameObject& object);
    Result<void> destroyComponent(Component& component);

    // Calls OnEnable or OnDisable if the component should start or stop running.
    void refreshRunning(Component& component);
    void refreshRunning(GameObject& object);

    Result<void> replaceScene(const collie::Object& file, const std::string& path);
    Result<std::unique_ptr<Scene>> readScene(const collie::Object& file, const std::string& path,
                                             std::shared_ptr<LoadedScene> loaded);
    Result<void> addScene(const std::shared_ptr<LoadedScene>& loaded);
    // Moves the persistent objects of a scene to the beginning of another one.
    static void keepPersistent(Scene& from, Scene& to);
    Result<void> unloadScene(LoadedScene& loaded);
    // Whether there was something to do.
    bool applySceneRequests();
    static void addMissingRequirements(GameObject& root);
    // Objects that were kept from another scene run already, so they are not in the list.
    void makeLive(Scene& scene, std::span<GameObject* const> roots);
    // The persistent object that was created from this entry of this scene, if it still exists.
    GameObject* findPersistent(Id64 id, const std::string& path) const;
    // Runs OnCreate for all, then OnEnable for all.
    void createAll(std::vector<Component*> components);
    // Runs OnDisable and OnDestroy, children first.
    void finishTree(GameObject& root);
    void finishComponent(Component& component);
    // Forgets the objects and components, then frees them.
    void release(std::vector<std::unique_ptr<GameObject>> objects, std::vector<std::unique_ptr<Component>> components);
    void destroyAll(Scene& scene);

    void sortUpdates();
    void runStart();
    void runFixedUpdate(float delta);
    void runUpdate(const FrameTime& time);
    void runStructure();
    void cancelSceneLoad(const std::string& next);
    // Cancels the scenes that would have been added to the ones that are replaced.
    void cancelAdditions(const std::string& next, const SceneLoad* change);
    bool applyRound();

    const std::vector<const collie::TypeInfo*>& typesDerivedFrom(std::type_index type);
    void insertSystem(std::unique_ptr<System> system);

    // Systems and services outlive every object, so they come first.
    const collie::TypeRegistry& registry_;
    labrador::AssetManager& assets_;
    WorldMode mode_;
    std::vector<Service> services_;
    std::vector<std::unique_ptr<System>> systems_[phaseCount];
    beagle::DebugDraw debugDraw_;

    EventDispatcher dispatcher_;
    EventChannel events_;

    SlotMap<GameObject*, GameObject> objects_;
    SlotMap<Component*, Component> components_;
    std::unordered_map<const collie::TypeInfo*, std::vector<Component*>> byType_;
    std::unordered_map<std::type_index, std::vector<const collie::TypeInfo*>> derivedTypes_;
    std::vector<Component*> fixedUpdates_;
    std::vector<Component*> updates_;
    bool updatesSorted_ = true;
    std::uint64_t nextCreationIndex_ = 1;
    std::uint64_t structureRevision_ = 1;

    // In edit mode, every version of a prefab that an instance was built from, because undo can bring it back.
    std::unordered_map<std::uint64_t, std::shared_ptr<const collie::Object>> prefabVersions_;
    std::vector<std::unique_ptr<Scene>> scenes_;
    std::uint64_t sceneChanges_ = 1;
    std::string requestedScene_;
    std::vector<std::shared_ptr<LoadedScene>> requestedAdditions_;
    std::vector<std::shared_ptr<LoadedScene>> pendingUnloads_;
    std::shared_ptr<SceneLoad> sceneLoad_;  // until its scene appears, or it fails
    std::vector<std::shared_ptr<SceneLoad>> addedLoads_;

    std::vector<Handle<Component>> pendingCreate_;
    std::vector<Handle<Component>> pendingStart_;
    std::vector<Handle<GameObject>> pendingDestroyObjects_;
    std::vector<Handle<Component>> pendingDestroyComponents_;

    Phase phase_ = Phase::Input;
    bool suspended_ = false;
    FrameTime time_;
    std::function<void(Phase)> observer_;
};

}  // namespace mutt::corgi
