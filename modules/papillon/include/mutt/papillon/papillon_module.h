#pragma once

#include "mutt/corgi/module.h"

namespace mutt::papillon {

// Adds the components of the UI and the UI service. Needs the services of Dalmatian and Vizsla.
class PapillonModule final : public corgi::Module {
public:
    std::string_view name() const override { return "papillon"; }
    void registerTypes(collie::TypeRegistry& registry) override;
    void addSystems(corgi::World& world) override;
};

}  // namespace mutt::papillon
