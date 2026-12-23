#pragma once

#include "mutt/corgi/module.h"

namespace mutt::poodle {

// Adds animation clips and animators.
class PoodleModule final : public corgi::Module {
public:
    std::string_view name() const override { return "poodle"; }
    void registerTypes(collie::TypeRegistry& registry) override;
    void registerLoaders(labrador::AssetManager& assets) override;
    void addSystems(corgi::World& world) override;
};

}  // namespace mutt::poodle
