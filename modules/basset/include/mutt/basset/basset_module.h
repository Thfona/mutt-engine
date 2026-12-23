#pragma once

#include <memory>

#include "mutt/basset/audio_service.h"
#include "mutt/corgi/module.h"

namespace mutt::basset {

// Adds sounds: the AudioSource component and the Audio service.
class BassetModule final : public corgi::Module {
public:
    explicit BassetModule(const newfoundland::Platform& platform) : platform_(platform) {}

    std::string_view name() const override { return "basset"; }
    std::string_view projectSection() const override { return "audio"; }
    void registerTypes(collie::TypeRegistry& registry) override;
    void registerLoaders(labrador::AssetManager& assets) override;
    Result<void> configure(const collie::Value& section) override;
    void addSystems(corgi::World& world) override;

private:
    const newfoundland::Platform& platform_;
    const collie::TypeRegistry* registry_ = nullptr;
    std::shared_ptr<MixerLibrary> library_;
    AudioSettings settings_;
};

}  // namespace mutt::basset
