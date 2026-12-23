#pragma once

#include "mutt/corgi/module.h"

namespace mutt::dachshund {

// Adds tilesets and tilemaps.
class DachshundModule final : public corgi::Module {
public:
    std::string_view name() const override { return "dachshund"; }
    void registerTypes(collie::TypeRegistry& registry) override;
    void registerLoaders(labrador::AssetManager& assets) override;
    void addSystems(corgi::World& world) override;
};

}  // namespace mutt::dachshund
