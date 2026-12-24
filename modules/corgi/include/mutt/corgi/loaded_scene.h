#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "mutt/basenji/result.h"
#include "mutt/corgi/component.h"

namespace mutt::corgi {

class Scene;

// What the game knows about one of the scenes of a world. It outlives the scene. See docs/specs/corgi.md §7.7.
class LoadedScene final : public collie::Reflected {
public:
    explicit LoadedScene(std::string path) : path_(std::move(path)) {}

    // Empty for a scene that was not loaded from a file.
    const std::string& path() const { return path_; }
    // False before its objects appear, and after they are gone.
    bool isLoaded() const { return scene_ != nullptr; }
    // Why it did not appear.
    const std::optional<std::string>& error() const { return error_; }
    std::vector<Handle<GameObject>> roots() const;
    // Destroys its objects in step 6 of the frame. One that has not appeared yet never will. Does nothing if it is gone
    // already. The last scene of a world cannot be unloaded.
    Result<void> unload();
    // nullptr unless it is loaded.
    Scene* scene() const { return scene_; }

private:
    friend class Scene;
    friend class SceneLoad;
    friend class World;

    std::string path_;
    Scene* scene_ = nullptr;
    bool unloading_ = false;
    std::optional<std::string> error_;
};

}  // namespace mutt::corgi
