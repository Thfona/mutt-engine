#pragma once

#include <memory>

#include "mutt/corgi/module.h"
#include "mutt/dalmatian/rendering_service.h"
#include "mutt/dalmatian/texture_packer.h"

namespace mutt::dalmatian {

// Adds sprites, cameras, textures, and the Screen service.
class DalmatianModule final : public corgi::Module {
public:
    // The device must outlive the module and every asset.
    explicit DalmatianModule(GpuDevice& gpu) : gpu_(gpu) {}

    std::string_view name() const override { return "dalmatian"; }
    std::string_view projectSection() const override { return "rendering"; }
    void registerTypes(collie::TypeRegistry& registry) override;
    void registerLoaders(labrador::AssetManager& assets) override;
    Result<void> configure(const collie::Value& section) override;
    void addSystems(corgi::World& world) override;
    void shutdown() override { renderer_.reset(); }

private:
    GpuDevice& gpu_;
    const collie::TypeRegistry* registry_ = nullptr;
    // Belongs to the textures.
    std::weak_ptr<TexturePacker> packer_;
    RenderingSettings settings_;
    std::unique_ptr<Renderer2D> renderer_;
};

}  // namespace mutt::dalmatian
