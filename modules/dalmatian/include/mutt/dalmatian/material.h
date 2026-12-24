#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>

#include "mutt/collie/var.h"
#include "mutt/dalmatian/render_list.h"
#include "mutt/dalmatian/shader.h"
#include "mutt/dalmatian/texture.h"
#include "mutt/labrador/asset_manager.h"

// Shaders with values, and what draws with them. See docs/specs/dalmatian.md §7.9.

namespace mutt::dalmatian {

class Renderer2D;

// A number, or up to four of them. Colours have premultiplied alpha.
struct MaterialValue {
    std::array<float, 4> numbers{};
    int count = 1;
    bool isColor = false;
    friend bool operator==(const MaterialValue&, const MaterialValue&) = default;

    static MaterialValue of(Color color);
    static Result<MaterialValue> read(const collie::Value& value);
    static Result<MaterialValue> from(const collie::Var& value);
    // Whether a shader value with this many numbers can have it. A colour can also be used without its alpha.
    bool fits(int components) const { return components == count || (isColor && components == 3); }
};
using MaterialValues = std::map<std::string, MaterialValue, std::less<>>;

// A .material file.
class MaterialAsset {
public:
    static constexpr const char* assetTypeName = "Material";
    struct Decoded {
        collie::AssetReference shader;
        Blend blend = Blend::Alpha;
        MaterialValues values;
        std::map<std::string, collie::AssetReference, std::less<>> textures;
    };

    // Empty if it did not load.
    const Shader* shader() const { return shader_.get(); }
    Blend blend() const { return blend_; }
    const ShaderUse& use() const { return use_; }
    // The same with other values.
    ShaderUse useWith(const MaterialValues& changes) const;

private:
    friend class MaterialLoader;
    labrador::AssetRef<Shader> shader_;
    Blend blend_ = Blend::Alpha;
    std::vector<labrador::AssetRef<Texture>> textures_;
    ShaderUse use_;
};

class MaterialLoader final : public labrador::AssetLoader<MaterialAsset> {
public:
    explicit MaterialLoader(GpuDevice& gpu) : gpu_(gpu) {}
    ~MaterialLoader() override;
    MaterialLoader(const MaterialLoader&) = delete;
    MaterialLoader& operator=(const MaterialLoader&) = delete;

    Result<MaterialAsset::Decoded> decode(std::span<const std::byte> bytes, const collie::Value& settings) override;
    labrador::AssetReferences references(const MaterialAsset::Decoded& decoded) const override;
    Result<std::unique_ptr<MaterialAsset>> finalize(MaterialAsset::Decoded decoded,
                                                    labrador::LoadContext& context) override;

private:
    GpuDevice& gpu_;
    TextureId white_ = TextureId::None;  // for textures that a material does not name
};

// The material of a component, and the values that belong to this component alone.
class MaterialChoice {
public:
    const labrador::AssetRef<MaterialAsset>& asset() const { return asset_; }
    // The component's own values are gone if it is another material.
    void setAsset(labrador::AssetRef<MaterialAsset> asset);
    // A number, a Vec2, a Color, or a list of up to four numbers.
    Result<void> setValue(const std::string& name, const collie::Var& value);
    void clearValues() { changes_.clear(); }

    // Changes how something is drawn. Does nothing without a material. The result is for this frame only.
    void apply(Material& material, const Renderer2D& renderer) const;

private:
    labrador::AssetRef<MaterialAsset> asset_;
    MaterialValues changes_;
    // Made of the material and the changes.
    mutable ShaderUse own_;
    mutable std::uint32_t version_ = 0;
    mutable bool outdated_ = false;
};

}  // namespace mutt::dalmatian
