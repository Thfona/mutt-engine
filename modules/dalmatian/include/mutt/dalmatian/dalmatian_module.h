#pragma once

#include <memory>

#include "mutt/corgi/module.h"
#include "mutt/dalmatian/rendering_service.h"
#include "mutt/dalmatian/texture_packer.h"

namespace mutt::dalmatian {

// Adds sprites, text, cameras, textures, fonts, and the Screen service.
class DalmatianModule final : public corgi::Module {
public:
    // The device must outlive the module and every asset.
    explicit DalmatianModule(GpuDevice& gpu);
    ~DalmatianModule() override;

    std::string_view name() const override { return "dalmatian"; }
    std::string_view projectSection() const override { return "rendering"; }
    void registerTypes(collie::TypeRegistry& registry) override;
    void registerLoaders(labrador::AssetManager& assets) override;
    Result<void> configure(const collie::Value& section) override;
    void addSystems(corgi::World& world) override;
    void shutdown() override;

private:
    GpuDevice& gpu_;
    const collie::TypeRegistry* registry_ = nullptr;
    // Belongs to the textures.
    std::weak_ptr<TexturePacker> packer_;
    RenderingSettings settings_;
    std::unique_ptr<Renderer2D> renderer_;
    labrador::AssetManager* assets_ = nullptr;
    std::shared_ptr<FontLibrary> fontLibrary_;
    std::unique_ptr<TextFonts> fonts_;
};

}  // namespace mutt::dalmatian
