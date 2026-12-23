#pragma once

#include "mutt/corgi/module.h"

namespace mutt::corgi {

// Registers GameObject, Component, Transform, and the Scene and Assets services, and loads .scene files.
class CorgiModule final : public Module {
public:
    std::string_view name() const override { return "corgi"; }
    void registerTypes(collie::TypeRegistry& registry) override;
    void registerLoaders(labrador::AssetManager& assets) override;
    void addSystems(World& world) override;
};

}  // namespace mutt::corgi
