#pragma once

#include "mutt/corgi/module.h"
#include "mutt/greyhound/time_service.h"

namespace mutt::greyhound {

// Adds the Time and Game services.
class GreyhoundModule final : public corgi::Module {
public:
    std::string_view name() const override { return "greyhound"; }
    std::string_view projectSection() const override { return "time"; }
    void registerTypes(collie::TypeRegistry& registry) override;
    Result<void> configure(const collie::Value& section) override;
    void addSystems(corgi::World& world) override;

private:
    const collie::TypeRegistry* registry_ = nullptr;
    TimeSettings settings_;
};

}  // namespace mutt::greyhound
