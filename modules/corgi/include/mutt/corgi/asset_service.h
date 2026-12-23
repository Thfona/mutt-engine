#pragma once

#include <memory>
#include <string>
#include <vector>

#include "mutt/corgi/world.h"
#include "mutt/labrador/asset_load.h"

namespace mutt::corgi {

// What scripts know as Assets.
class AssetService final : public collie::Reflected {
public:
    explicit AssetService(World& world) : world_(world) {}

    std::shared_ptr<labrador::AssetLoad> loadAsync(const std::vector<std::string>& paths) const {
        return world_.assets().loadAsync(paths);
    }

private:
    World& world_;
};

// Hands out the results of background work at the start of every frame.
class LoadingSystem final : public System {
public:
    Phase phase() const override { return Phase::Input; }
    int order() const override { return -1000; }
    void run(World& world, const FrameTime&) override { world.assets().updateLoading(); }
};

}  // namespace mutt::corgi
