#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "mutt/dalmatian/gpu_device.h"
#include "mutt/labrador/asset_manager.h"

// Shaders of a game. See docs/specs/dalmatian.md §7.9 and §7.10.

namespace mutt::dalmatian {

// What a shader is for, which follows from the file of the engine that it includes.
enum class ShaderKind : std::uint8_t { Sprite, Screen };

// The names in the #include lines of a shader, without those of the engine.
std::vector<std::string> shaderIncludes(std::string_view text);
// The file that such a name means, such as "res://noise.hlsli". Empty if it is outside of the project.
std::string includedPath(const std::string& from, std::string_view name);

// The place of the first texture of a material, after the image and the light on sprites.
constexpr std::uint32_t firstMaterialTexture(ShaderKind kind) { return kind == ShaderKind::Sprite ? 2 : 1; }

// A value that materials set, such as `float2 speed;`.
struct ShaderValue {
    std::string name;
    int components = 1;        // from 1 to 4
    std::uint32_t offset = 0;  // in bytes, in the values that a draw call passes
    friend bool operator==(const ShaderValue&, const ShaderValue&) = default;
};

struct ShaderInputs {
    static constexpr std::uint32_t largestSize = 256;
    static constexpr std::size_t mostTextures = 4;

    ShaderKind kind = ShaderKind::Sprite;
    std::vector<ShaderValue> values{};
    std::uint32_t size = 0;  // of all values, in bytes
    std::vector<std::string> textures{};

    const ShaderValue* find(std::string_view name) const;
    friend bool operator==(const ShaderInputs&, const ShaderInputs&) = default;
};

class Shader {
public:
    static constexpr const char* assetTypeName = "Shader";
    struct Decoded {
        ShaderInputs inputs;
        std::vector<std::byte> dxil;
        std::vector<std::byte> spirv;
    };

    Shader(GpuDevice& gpu, ProgramId program, ShaderInputs inputs)
        : gpu_(gpu), program_(program), inputs_(std::move(inputs)) {}
    ~Shader() { gpu_.destroyProgram(program_); }
    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;

    ProgramId program() const { return program_; }
    const ShaderInputs& inputs() const { return inputs_; }

private:
    GpuDevice& gpu_;
    ProgramId program_;
    ShaderInputs inputs_;
};

// Compiles .hlsl files with a program of its own, which is beside the editor.
class ShaderLoader final : public labrador::AssetLoader<Shader> {
public:
    // The compiler is only needed for shaders that are not in the cache.
    ShaderLoader(GpuDevice& gpu, newfoundland::FileSystem& files) : gpu_(gpu), files_(files) {}

    int importVersion() const override { return 3; }
    Result<std::vector<std::byte>> import(std::span<const std::byte> bytes, const collie::Value& settings,
                                          labrador::ImportContext& context) override;
    Result<std::vector<std::byte>> forGames(std::vector<std::byte> imported) override;
    Result<Shader::Decoded> decode(std::span<const std::byte> bytes, const collie::Value& settings) override;
    Result<std::unique_ptr<Shader>> finalize(Shader::Decoded decoded, labrador::LoadContext& context) override;

private:
    GpuDevice& gpu_;
    newfoundland::FileSystem& files_;
};

// A file that shaders include. It is an asset so that the editor shows it, but only shaders read it.
struct ShaderInclude {
    static constexpr const char* assetTypeName = "ShaderInclude";
    struct Decoded {};
};

class ShaderIncludeLoader final : public labrador::AssetLoader<ShaderInclude> {
public:
    bool belongsInGames() const override { return false; }
    Result<ShaderInclude::Decoded> decode(std::span<const std::byte>, const collie::Value&) override {
        return ShaderInclude::Decoded();
    }
    Result<std::unique_ptr<ShaderInclude>> finalize(ShaderInclude::Decoded, labrador::LoadContext&) override {
        return std::make_unique<ShaderInclude>();
    }
};

}  // namespace mutt::dalmatian
