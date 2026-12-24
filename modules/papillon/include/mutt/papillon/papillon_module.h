#pragma once

#include <string>
#include <utility>
#include <vector>

#include "mutt/corgi/module.h"
#include "mutt/papillon/localization.h"

namespace mutt::papillon {

// Adds the components of the UI, the UI service, and texts in several languages. Needs the services of Dalmatian and Vizsla.
class PapillonModule final : public corgi::Module {
public:
    // The languages of the player, such as "de-DE", with the best one first.
    explicit PapillonModule(std::vector<std::string> preferredLanguages = {})
        : preferredLanguages_(std::move(preferredLanguages)) {}

    std::string_view name() const override { return "papillon"; }
    std::string_view projectSection() const override { return "localization"; }
    void registerTypes(collie::TypeRegistry& registry) override;
    void registerLoaders(labrador::AssetManager& assets) override;
    Result<void> configure(const collie::Value& section) override;
    void addSystems(corgi::World& world) override;
    void shutdown() override;

private:
    std::vector<std::string> preferredLanguages_;
    LocalizationSettings localization_;
    labrador::AssetManager* assets_ = nullptr;
};

}  // namespace mutt::papillon
