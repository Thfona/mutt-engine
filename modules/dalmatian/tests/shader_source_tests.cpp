#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <map>
#include <string>
#include <vector>

#include "shader_source.h"

using namespace mutt;
using namespace mutt::dalmatian;

namespace {

struct Files {
    std::map<std::string, std::string> texts{};

    Result<ShaderSource> prepare(const std::string& text, const std::string& path = "res://shaders/flash.hlsl") const {
        return prepareShader(path, text, [&](const std::string& name) -> Result<std::string> {
            const auto it = texts.find(name);
            return it != texts.end() ? Result<std::string>(it->second)
                                     : Error(ErrorCode::NotFound, "file not found");
        });
    }
    std::string mistake(const std::string& text) const {
        const auto result = prepare(text);
        REQUIRE_FALSE(result.ok());
        return result.error().text();
    }
};

const std::string sprite = "#include \"mutt/sprite.hlsli\"\n";
const std::string shade = "float4 shade(Sprite sprite) { return sprite.tint; }\n";

}  // namespace

TEST_CASE("the files that a shader includes are found, but not those of the engine or in comments") {
    CHECK(shaderIncludes(sprite + "  #  include \"../noise.hlsli\" // yes\r\n// #include \"old.hlsli\"\n#include \"a.hlsli\"") ==
          std::vector<std::string>{"../noise.hlsli", "a.hlsli"});
    CHECK(includedPath("res://shaders/flash.hlsl", "../noise.hlsli") == "res://noise.hlsli");
    CHECK(includedPath("res://flash.hlsl", "../noise.hlsli").empty());
}

TEST_CASE("the values and textures of a shader are found, and get places without gaps where they fit") {
    const Files files;

    const auto result = files.prepare(sprite + R"(
float amount;   // how much
float3 color;
float2 a, b;
Texture2D noise;
/* float hidden; */
static const float fixed = 2.0;
struct Pair { float first; float second; };
float helper(float x) { float inside; inside = x; return inside; }
)" + shade);

    REQUIRE(result.ok());
    const ShaderInputs& inputs = result->inputs;
    CHECK(inputs.kind == ShaderKind::Sprite);
    // A value never crosses a border of 16 bytes.
    CHECK(inputs.values == std::vector<ShaderValue>{{"amount", 1, 0}, {"color", 3, 4}, {"a", 2, 16}, {"b", 2, 24}});
    CHECK(inputs.size == 32);
    CHECK(inputs.textures == std::vector<std::string>{"noise"});
    CHECK(result->code.find("packoffset(c0.y)") != std::string::npos);
}

TEST_CASE("the engine's file says what a shader is for") {
    const Files files{{{"res://common.hlsli", "#pragma once\n#include \"mutt/screen.hlsli\"\n"}}};

    const auto screen = files.prepare("#include \"../common.hlsli\"\n#include \"res://common.hlsli\"\n"
                                      "float4 shade(float2 uv) { return sampleScreen(uv); }");
    REQUIRE(screen.ok());
    CHECK(screen->inputs.kind == ShaderKind::Screen);

    CHECK(files.mistake("float4 shade(float2 uv) { return 1; }").starts_with("res://shaders/flash.hlsl:1: a shader must"));
    CHECK(files.mistake(sprite + "#include \"../common.hlsli\"\n" + shade)
              .starts_with("res://common.hlsli:2: a shader is either"));
}

TEST_CASE("a mistake in the declarations of a shader names the file and the line") {
    const Files files{{{"res://shaders/loop.hlsli", "\n#include \"loop.hlsli\"\n"},
                       {"res://shaders/bad.hlsli", "\n\nint count;\n"}}};
    const auto [text, expected] = GENERATE(table<std::string, std::string>({
        {"float4x4 matrix;\n", "res://shaders/flash.hlsl:2: a material cannot set a value of the type float4x4"},
        {"float amount = 1.0;\n", "res://shaders/flash.hlsl:2: the material gives a value its content"},
        {"float list[4];\n", "res://shaders/flash.hlsl:2: \"[\" is not possible"},
        {"Texture2D image : register(t0);\n", "res://shaders/flash.hlsl:2: \":\" is not possible"},
        {"\ncbuffer Values { float a; };\n", "res://shaders/flash.hlsl:3: values for materials"},
        {"float a;\nfloat2 a;\n", "res://shaders/flash.hlsl:3: \"a\" is declared twice"},
        {"Texture2D a, b, c, d, e;\n", "res://shaders/flash.hlsl:2: a shader can have at most 4 textures"},
        {"#include \"loop.hlsli\"\n", "res://shaders/loop.hlsli:2: files include each other"},
        {"#include \"bad.hlsli\"\n", "res://shaders/bad.hlsli:3: a material cannot set a value of the type int"},
        {"#include \"gone.hlsli\"\n", "res://shaders/flash.hlsl:2: res://shaders/gone.hlsli cannot be read"},
        {"#include \"../../gone.hlsli\"\n", "res://shaders/flash.hlsl:2: \"../../gone.hlsli\" is outside"},
        {"#include \"mutt/magic.hlsli\"\n", "res://shaders/flash.hlsl:2: the engine has no file"},
    }));
    CAPTURE(text);

    CHECK(files.mistake(sprite + text + shade).starts_with(expected));
}

TEST_CASE("a shader without its function, or with too many values, is refused") {
    const Files files;

    CHECK(files.mistake(sprite + "float amount;\n").find("there is no function \"float4 shade(Sprite sprite)\"") !=
          std::string::npos);
    std::string many = sprite;
    for (int i = 0; i < 17; ++i) {
        many += "float4 v" + std::to_string(i) + ";\n";
    }
    CHECK(files.mistake(many + shade).starts_with("res://shaders/flash.hlsl:18: the values of a shader can have"));
}

TEST_CASE("a file that is included twice declares its values once") {
    const Files files{{{"res://shaders/guard.hlsli", "#ifndef GUARD\n#define GUARD \\\n 1\nfloat amount;\n#endif\n"}}};

    const auto result =
        files.prepare(sprite + "#include \"guard.hlsli\"\n#include \"guard.hlsli\"\n" + shade);

    REQUIRE(result.ok());
    CHECK(result->inputs.values.size() == 1);
}
