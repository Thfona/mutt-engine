#pragma once

#include <chrono>
#include <optional>

#include "mutt/corgi/module.h"

namespace mutt::husky {

// Adds the Script component, and makes everything that is registered with Collie available to Lua.
class HuskyModule final : public corgi::Module {
public:
    // The limit is that of ScriptService::setTimeLimit, for every world.
    explicit HuskyModule(std::optional<std::chrono::milliseconds> timeLimit = {}) : timeLimit_(timeLimit) {}

    std::string_view name() const override { return "husky"; }
    void registerTypes(collie::TypeRegistry& registry) override;
    void registerLoaders(labrador::AssetManager& assets) override;
    void addSystems(corgi::World& world) override;

private:
    std::optional<std::chrono::milliseconds> timeLimit_;
};

}  // namespace mutt::husky
