#pragma once

#include <functional>
#include <string>

#include "mutt/basenji/result.h"
#include "mutt/dalmatian/shader.h"

// Turns the shader of a game into one that the compiler understands. See docs/specs/dalmatian.md §7.10.

namespace mutt::dalmatian {

struct ShaderSource {
    std::string code;  // everything in one text, which says where each line came from
    ShaderInputs inputs;
};

// Reads a file that the shader includes, such as "res://shaders/noise.hlsli".
using ReadInclude = std::function<Result<std::string>(const std::string& path)>;

// Errors name the file and the line, such as "res://flash.hlsl:4: ...".
Result<ShaderSource> prepareShader(const std::string& path, std::string_view text, const ReadInclude& read);

}  // namespace mutt::dalmatian
