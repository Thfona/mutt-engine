#pragma once

#include "mutt/boxer/physics_service.h"
#include "mutt/corgi/module.h"

namespace mutt::boxer {

// Adds bodies, colliders, the character controller, and the Physics service.
class BoxerModule final : public corgi::Module {
public:
    std::string_view name() const override { return "boxer"; }
    std::string_view projectSection() const override { return "physics"; }
    void registerTypes(collie::TypeRegistry& registry) override;
    Result<void> configure(const collie::Value& section) override;
    void addSystems(corgi::World& world) override;

private:
    const collie::TypeRegistry* registry_ = nullptr;
    PhysicsSettings settings_;
};

}  // namespace mutt::boxer
