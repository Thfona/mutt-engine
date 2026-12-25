#include "mutt/dalmatian/shader.h"

#include <array>
#include <chrono>
#include <format>
#include <future>
#include <utility>

#include "mutt/collie/value.h"
#include "mutt/newfoundland/process.h"
#include "mutt/newfoundland/thread.h"
#include "shader_source.h"
#include "sprite_program.h"

namespace mutt::dalmatian {
namespace {

using collie::Value;
using newfoundland::FileSystem;
using newfoundland::joinPath;

constexpr std::string_view format = "mutt.shader";
constexpr int formatVersion = 1;
constexpr std::size_t shownMistakes = 5;
#ifdef _WIN32
constexpr std::string_view compilerName = "shadercross.exe";
constexpr bool gamesNeedDxil = true;
#else
constexpr std::string_view compilerName = "shadercross";
constexpr bool gamesNeedDxil = false;
#endif

std::string textOf(std::span<const std::byte> bytes) {
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

Result<std::string> findCompiler(const FileSystem& files) {
    // Beside the program or one folder above in an installed copy, and then in the build folder of the engine.
    for (const std::string_view place : {"", "../", "../../shadercross/"}) {
        std::string path = joinPath(files.programFolder(), std::string(place) + std::string(compilerName));
        if (files.isFile(path)) {
            return path;
        }
    }
    return Error(ErrorCode::NotFound,
                 "the shader has not been compiled yet, and the compiler is not beside this program. Open the project in "
                 "the editor first");
}

// The lines with mistakes, which begin with the file, the line, and the column.
std::string mistakesIn(std::string_view output) {
    constexpr std::string_view mark = ": error: ";
    constexpr std::string_view introduction = "HLSL compilation failed: ";
    std::string result;
    std::size_t count = 0;
    while (!output.empty()) {
        const std::size_t end = output.find('\n');
        std::string_view line = output.substr(0, end);
        output = end == std::string_view::npos ? std::string_view() : output.substr(end + 1);
        const std::size_t at = line.find(mark);
        if (at == std::string_view::npos || count++ >= shownMistakes) {
            continue;
        }
        const std::size_t before = line.find(introduction);
        const std::size_t start = before < at ? before + introduction.size() : 0;
        const std::string_view message = line.substr(at + mark.size());
        result += std::format("{}{}: {}", result.empty() ? "" : "\n", line.substr(start, at - start),
                              message.ends_with('\r') ? message.substr(0, message.size() - 1) : message);
    }
    if (count > shownMistakes) {
        result += std::format("\nand {} more", count - shownMistakes);
    }
    return result;
}

struct Compiled {
    ShaderInputs inputs;
    std::vector<std::byte> dxil;
    std::vector<std::byte> spirv;
};

// A description in JSON, a zero, and the code in both formats.
Result<std::vector<std::byte>> pack(const Compiled& shader) {
    collie::Object header = collie::makeFile(format, formatVersion);
    header.set("kind", shader.inputs.kind == ShaderKind::Sprite ? "sprite" : "screen");
    collie::Array values;
    for (const ShaderValue& value : shader.inputs.values) {
        collie::Object entry;
        entry.set("name", value.name);
        entry.set("components", value.components);
        entry.set("offset", static_cast<std::int64_t>(value.offset));
        values.emplace_back(std::move(entry));
    }
    header.set("values", std::move(values));
    collie::Array textures;
    for (const std::string& name : shader.inputs.textures) {
        textures.emplace_back(name);
    }
    header.set("textures", std::move(textures));
    header.set("dxil", static_cast<std::int64_t>(shader.dxil.size()));
    MUTT_TRY_ASSIGN(const std::string text, collie::write(std::move(header)));
    const auto description = std::as_bytes(std::span(text));
    std::vector<std::byte> bytes(description.begin(), description.end());
    bytes.push_back(std::byte{0});
    bytes.insert(bytes.end(), shader.dxil.begin(), shader.dxil.end());
    bytes.insert(bytes.end(), shader.spirv.begin(), shader.spirv.end());
    return bytes;
}

Result<Compiled> unpack(std::span<const std::byte> bytes) {
    const Error damaged(ErrorCode::InvalidData, "the compiled shader is damaged");
    const std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    const std::size_t end = text.find('\0');
    if (end == std::string_view::npos) {
        return damaged;
    }
    MUTT_TRY_ASSIGN(const collie::Object header, collie::parseFile(text.substr(0, end), format, formatVersion));
    const Value* kind = header.find("kind");
    const Value* values = header.find("values");
    const Value* textures = header.find("textures");
    const Value* dxil = header.find("dxil");
    if (!kind || !kind->asString() || !values || !values->asArray() || !textures || !textures->asArray() || !dxil ||
        !dxil->asInt()) {
        return damaged;
    }
    Compiled shader;
    shader.inputs.kind = *kind->asString() == "screen" ? ShaderKind::Screen : ShaderKind::Sprite;
    for (const Value& entry : *values->asArray()) {
        const collie::Object* object = entry.asObject();
        const Value* name = object ? object->find("name") : nullptr;
        const Value* components = object ? object->find("components") : nullptr;
        const Value* offset = object ? object->find("offset") : nullptr;
        if (!name || !name->asString() || !components || !components->asInt() || !offset || !offset->asInt() ||
            *components->asInt() < 1 || *components->asInt() > 4 || *offset->asInt() < 0 ||
            *offset->asInt() + *components->asInt() * 4 > ShaderInputs::largestSize) {
            return damaged;
        }
        const ShaderValue& value = shader.inputs.values.emplace_back(ShaderValue{
            *name->asString(), static_cast<int>(*components->asInt()), static_cast<std::uint32_t>(*offset->asInt())});
        shader.inputs.size =
            std::max(shader.inputs.size, value.offset + static_cast<std::uint32_t>(value.components) * 4);
    }
    for (const Value& name : *textures->asArray()) {
        if (!name.asString() || shader.inputs.textures.size() == ShaderInputs::mostTextures) {
            return damaged;
        }
        shader.inputs.textures.push_back(*name.asString());
    }
    const auto code = bytes.subspan(end + 1);
    if (*dxil->asInt() < 0 || static_cast<std::uint64_t>(*dxil->asInt()) > code.size()) {
        return damaged;
    }
    const auto first = code.first(static_cast<std::size_t>(*dxil->asInt()));
    const auto second = code.subspan(first.size());
    shader.dxil.assign(first.begin(), first.end());
    shader.spirv.assign(second.begin(), second.end());
    return shader;
}

}  // namespace

Result<std::vector<std::byte>> ShaderLoader::import(std::span<const std::byte> bytes, const Value&,
                                                    labrador::ImportContext& context) {
    MUTT_TRY_ASSIGN(ShaderSource source,
                    prepareShader(context.path(), textOf(bytes), [&](const std::string& path) -> Result<std::string> {
                        MUTT_TRY_ASSIGN(const std::vector<std::byte> text, context.read(path));
                        return textOf(text);
                    }));
    MUTT_TRY_ASSIGN(const std::string compiler, findCompiler(files_));
    MUTT_TRY_ASSIGN(const std::string folder, context.workFolder());
    const std::string input = joinPath(folder, "shader.hlsl");
    MUTT_TRY(files_.writeAtomic(input, std::string_view(source.code)));
    const auto compile = [&](const std::string& target) -> Result<std::vector<std::byte>> {
        const std::string output = joinPath(folder, "shader." + target);
        MUTT_TRY_ASSIGN(const newfoundland::ProgramResult result,
                        newfoundland::runProgram({compiler, input, "-s", "HLSL", "-d", target, "-t", "fragment", "-e",
                                                  "main", "-o", output},
                                                 std::chrono::minutes(2)));
        if (result.exitCode != 0) {
            const std::string mistakes = mistakesIn(result.output);
            return Error(ErrorCode::InvalidData, mistakes.empty() ? "the shader compiler failed: " + result.output
                                                                  : mistakes);
        }
        return files_.read(output);
    };
    // Both formats on every system, so that a mistake that only one of them has is found early.
    auto other = std::async(std::launch::async, [&] {
        const newfoundland::ThreadCleanup cleanup;
        return compile("DXIL");
    });
    auto spirv = compile("SPIRV");
    auto dxil = other.get();
    if (!spirv || !dxil) {
        return spirv ? std::move(dxil).error() : std::move(spirv).error();
    }
    return pack({std::move(source.inputs), std::move(dxil).value(), std::move(spirv).value()});
}

Result<std::vector<std::byte>> ShaderLoader::forGames(std::vector<std::byte> imported) {
    if (gamesNeedDxil) {
        return imported;
    }
    MUTT_TRY_ASSIGN(Compiled shader, unpack(imported));
    shader.dxil.clear();
    return pack(shader);
}

Result<Shader::Decoded> ShaderLoader::decode(std::span<const std::byte> bytes, const Value&) {
    MUTT_TRY_ASSIGN(Compiled shader, unpack(bytes));
    return Shader::Decoded{std::move(shader.inputs), std::move(shader.dxil), std::move(shader.spirv)};
}

Result<std::unique_ptr<Shader>> ShaderLoader::finalize(Shader::Decoded decoded, labrador::LoadContext&) {
    const ShaderCode code{.dxil = decoded.dxil,
                          .spirv = decoded.spirv,
                          .samplers = firstMaterialTexture(decoded.inputs.kind) +
                                      static_cast<std::uint32_t>(decoded.inputs.textures.size()),
                          .uniformBuffers = decoded.inputs.values.empty() ? 1u : 2u};
    MUTT_TRY_ASSIGN(const ProgramId program, gpu_.createProgram(spriteProgram(code)));
    return std::make_unique<Shader>(gpu_, program, std::move(decoded.inputs));
}

}  // namespace mutt::dalmatian
