#pragma once

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "mutt/labrador/asset_load.h"

namespace mutt::corgi {

// A scene that is loaded in the background, while the current one keeps running. See docs/specs/corgi.md §7.5.
class SceneLoad final : public collie::Reflected {
public:
    SceneLoad(std::string path, bool activated) : path_(std::move(path)), activated_(activated) {}

    // From 0 to 1, by bytes. Never goes backwards.
    float progress() const { return assets_ ? assets_->progress() : progress_; }
    // Whether the change can happen without waiting.
    bool isReady() const { return ready_; }
    // Why the scene will not appear.
    const std::optional<std::string>& error() const { return error_; }
    // Changes to the scene in step 6 of the frame, or as soon as it is ready.
    void activate() { activated_ = true; }

private:
    friend class World;

    // Lets go of the assets.
    void finish(std::optional<std::string> error) {
        progress_ = progress();
        assets_.reset();
        error_ = std::move(error);
        ready_ = ready_ && !error_;
    }

    std::string path_;
    bool activated_ = false;
    bool ready_ = false;
    float progress_ = 0.0f;
    std::shared_ptr<labrador::AssetLoad> assets_;
    std::optional<std::string> error_;
};

}  // namespace mutt::corgi
