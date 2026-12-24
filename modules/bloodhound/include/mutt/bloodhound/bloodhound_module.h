#pragma once

#include "mutt/corgi/module.h"

namespace mutt::bloodhound {

// Adds paths across tilemaps.
class BloodhoundModule final : public corgi::Module {
public:
    std::string_view name() const override { return "bloodhound"; }
    void registerTypes(collie::TypeRegistry& registry) override;
    void addSystems(corgi::World& world) override;
};

}  // namespace mutt::bloodhound
