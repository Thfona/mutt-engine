#pragma once

#include "mutt/corgi/module.h"
#include "mutt/newfoundland/platform.h"
#include "mutt/vizsla/actions.h"

namespace mutt::vizsla {

// Adds the Input service.
class VizslaModule final : public corgi::Module {
public:
    explicit VizslaModule(const newfoundland::Platform& platform) : platform_(platform) {}

    std::string_view name() const override { return "vizsla"; }
    std::string_view projectSection() const override { return "input"; }
    void registerTypes(collie::TypeRegistry& registry) override;
    Result<void> configure(const collie::Value& section) override;
    void addSystems(corgi::World& world) override;

private:
    const newfoundland::Platform& platform_;
    InputSettings settings_;
};

}  // namespace mutt::vizsla
