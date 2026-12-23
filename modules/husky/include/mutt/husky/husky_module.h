#pragma once

#include "mutt/corgi/module.h"

namespace mutt::husky {

// Adds the Script component, and makes everything that is registered with Collie available to Lua.
class HuskyModule final : public corgi::Module {
public:
    std::string_view name() const override { return "husky"; }
    void registerTypes(collie::TypeRegistry& registry) override;
    void registerLoaders(labrador::AssetManager& assets) override;
    void addSystems(corgi::World& world) override;
};

}  // namespace mutt::husky
