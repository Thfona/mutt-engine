#pragma once

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "mutt/corgi/loaded_scene.h"
#include "mutt/labrador/asset_load.h"

namespace mutt::corgi {

// A scene that is loaded in the background, while the current one keeps running. See docs/specs/corgi.md §7.5.
class SceneLoad final : public collie::Reflected {
public:
    // With `added`, the other scenes stay, and that is the new one.
    SceneLoad(std::string path, bool activated, std::shared_ptr<LoadedScene> added = nullptr)
        : path_(std::move(path)), activated_(activated), added_(std::move(added)) {}

    // From 0 to 1, by bytes. Never goes backwards.
    float progress() const { return assets_ ? assets_->progress() : progress_; }
    // Whether the change can happen without waiting.
    bool isReady() const { return ready_; }
    // Why the scene will not appear.
    const std::optional<std::string>& error() const { return error_; }
    // Changes to the scene in step 6 of the frame, or as soon as it is ready.
    void activate() { activated_ = true; }
    // The scene, if it is loaded in addition to the others.
    const std::shared_ptr<LoadedScene>& added() const { return added_; }

private:
    friend class World;

    // Lets go of the assets.
    void finish(std::optional<std::string> error) {
        progress_ = progress();
        assets_.reset();
        error_ = std::move(error);
        if (added_ && error_) {
            added_->error_ = error_;
        }
        ready_ = ready_ && !error_;
    }

    std::string path_;
    bool activated_ = false;
    bool ready_ = false;
    float progress_ = 0.0f;
    std::shared_ptr<LoadedScene> added_;
    std::shared_ptr<const SceneLoad> after_;  // the change of scene that comes before this one
    std::shared_ptr<labrador::AssetLoad> assets_;
    std::optional<std::string> error_;
};

}  // namespace mutt::corgi
