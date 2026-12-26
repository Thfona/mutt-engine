#include "shader_source.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <format>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "mutt_screen_hlsli.h"
#include "mutt_sprite_hlsli.h"

namespace mutt::dalmatian {
namespace {

constexpr int deepestInclude = 16;

struct Token {
    std::string_view text;
    std::size_t start = 0;
};

Error mistake(const std::string& path, int line, std::string_view text) {
    return Error(ErrorCode::InvalidData, std::format("{}:{}: {}", path, line, text));
}

bool isNameCharacter(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

std::string_view trimmed(std::string_view text) {
    const std::size_t start = text.find_first_not_of(" \t\r");
    return start == std::string_view::npos
               ? std::string_view()
               : text.substr(start, text.find_last_not_of(" \t\r") - start + 1);
}

// Comments become spaces. The lines stay as they are.
std::string withoutComments(std::string_view text) {
    std::string result(text);
    enum class State { Code, Line, Block, Text } state = State::Code;
    for (std::size_t i = 0; i < result.size(); ++i) {
        const char c = result[i];
        const char next = i + 1 < result.size() ? result[i + 1] : '\0';
        switch (state) {
            case State::Code:
                if (c == '/' && (next == '/' || next == '*')) {
                    state = next == '/' ? State::Line : State::Block;
                    result[i] = result[i + 1] = ' ';
                    ++i;
                } else if (c == '"') {
                    state = State::Text;
                }
                break;
            case State::Line:
                if (c == '\n') {
                    state = State::Code;
                } else {
                    result[i] = ' ';
                }
                break;
            case State::Block:
                if (c == '*' && next == '/') {
                    state = State::Code;
                    result[i] = result[i + 1] = ' ';
                    ++i;
                } else if (c != '\n') {
                    result[i] = ' ';
                }
                break;
            case State::Text:
                if (c == '"' || c == '\n') {
                    state = State::Code;
                }
                break;
        }
    }
    return result;
}

// What stands between the quotes if the line is an #include.
std::optional<std::string_view> includedName(std::string_view line) {
    std::string_view rest = trimmed(line);
    for (const std::string_view part : {"#", "include"}) {
        if (!rest.starts_with(part)) {
            return std::nullopt;
        }
        rest = trimmed(rest.substr(part.size()));
    }
    if (rest.size() < 3 || rest.front() != '"' || rest.back() != '"') {
        return std::nullopt;
    }
    return rest.substr(1, rest.size() - 2);
}

class Preparer {
public:
    explicit Preparer(const ReadInclude& read) : read_(read) {}

    Result<ShaderSource> prepare(const std::string& path, std::string_view text) {
        MUTT_TRY(add(path, text, 0));
        if (!kind_) {
            return mistake(path, 1,
                           "a shader must include \"mutt/sprite.hlsli\" for sprites, or \"mutt/screen.hlsli\" for "
                           "full-screen effects");
        }
        if (!hasShade_) {
            return mistake(path, 1,
                           *kind_ == ShaderKind::Sprite ? "there is no function \"float4 shade(Sprite sprite)\""
                                                        : "there is no function \"float4 shade(float2 uv)\"");
        }
        ShaderSource result;
        result.inputs = std::move(inputs_);
        result.inputs.kind = *kind_;
        const bool isSprite = *kind_ == ShaderKind::Sprite;
        const std::string_view library =
            isSprite ? std::string_view(reinterpret_cast<const char*>(resources::mutt_sprite_hlsli),
                                        sizeof(resources::mutt_sprite_hlsli))
                     : std::string_view(reinterpret_cast<const char*>(resources::mutt_screen_hlsli),
                                        sizeof(resources::mutt_screen_hlsli));
        result.code = std::format("#line 1 \"engine://mutt/{}.hlsli\"\n{}\n", isSprite ? "sprite" : "screen", library);
        if (!result.inputs.values.empty()) {
            result.code += "cbuffer MuttValues : register(b1, space3) {\n";
            for (const ShaderValue& value : result.inputs.values) {
                const char element = "xyzw"[value.offset % 16 / 4];
                result.code += std::format("float{} {} : packoffset(c{}.{});\n",
                                           value.components == 1 ? "" : std::to_string(value.components), value.name,
                                           value.offset / 16, element);
            }
            result.code += "};\n";
        }
        for (std::size_t i = 0; i < result.inputs.textures.size(); ++i) {
            const std::string& name = result.inputs.textures[i];
            result.code += std::format(
                "Texture2D {0} : register(t{1}, space2);\nSamplerState {0}Sampler : register(s{1}, space2);\n", name,
                i + firstMaterialTexture(*kind_));
        }
        result.code += code_;
        return result;
    }

private:
    // Adds a file, and those that it includes where it does so.
    Result<void> add(const std::string& path, std::string_view text, int depth) {
        std::string clean = withoutComments(text);
        MUTT_TRY(takeValues(path, clean));
        const auto mark = [&](int line) { code_ += std::format("#line {} \"{}\"\n", line, path); };
        mark(1);
        int line = 0;
        for (std::size_t start = 0; start < clean.size();) {
            ++line;
            const std::size_t end = std::min(clean.find('\n', start), clean.size());
            const std::string_view content = std::string_view(clean).substr(start, end - start);
            start = end + 1;
            std::string_view command = trimmed(content);
            if (command.starts_with('#')) {
                command = trimmed(command.substr(1));
                if (command.starts_with("pragma") && trimmed(command.substr(6)) == "once") {
                    once_.insert(path);
                    code_ += '\n';
                    continue;
                }
                if (command.starts_with("include")) {
                    MUTT_TRY(include(path, line, trimmed(command.substr(7)), depth));
                    mark(line + 1);
                    continue;
                }
            }
            code_ += trimmedEnd(content);
            code_ += '\n';
        }
        return {};
    }

    static std::string_view trimmedEnd(std::string_view text) {
        return text.ends_with('\r') ? text.substr(0, text.size() - 1) : text;
    }

    Result<void> include(const std::string& path, int line, std::string_view argument, int depth) {
        if (argument.size() < 3 || argument.front() != '"' || argument.back() != '"') {
            return mistake(path, line, "#include needs the name of a file in quotes");
        }
        const std::string_view name = argument.substr(1, argument.size() - 2);
        if (name.starts_with("mutt/")) {
            const auto kind = name == "mutt/sprite.hlsli"   ? std::optional(ShaderKind::Sprite)
                              : name == "mutt/screen.hlsli" ? std::optional(ShaderKind::Screen)
                                                            : std::nullopt;
            if (!kind) {
                return mistake(path, line, std::format("the engine has no file \"{}\"", name));
            }
            if (kind_ && kind_ != kind) {
                return mistake(path, line, "a shader is either for sprites or for full-screen effects");
            }
            kind_ = kind;
            return {};
        }
        const std::string file = includedPath(path, name);
        if (file.empty()) {
            return mistake(path, line, std::format("\"{}\" is outside of the project", name));
        }
        if (once_.contains(file)) {
            return {};
        }
        if (depth == deepestInclude) {
            return mistake(path, line, "files include each other in a circle");
        }
        const auto text = read_(file);
        if (!text) {
            return mistake(path, line, std::format("{} cannot be read: {}", file, text.error().text()));
        }
        return add(file, *text, depth + 1);
    }

    static int lineOf(std::string_view text, std::size_t position) {
        return 1 + static_cast<int>(std::ranges::count(text.substr(0, position), '\n'));
    }

    // Finds the values and textures that materials set, and removes them from the code. They get fixed places at its
    // beginning, because SDL needs to know where they are.
    Result<void> takeValues(const std::string& path, std::string& text) {
        std::vector<Token> statement;  // so far, outside of any function
        int depth = 0;
        const auto clear = [&](std::size_t from, std::size_t to) {
            for (std::size_t i = from; i <= to; ++i) {
                text[i] = text[i] == '\n' ? '\n' : ' ';
            }
        };
        for (std::size_t i = 0; i < text.size(); ++i) {
            const char c = text[i];
            if (std::isspace(static_cast<unsigned char>(c))) {
                continue;
            }
            if (c == '#' && isLineStart(text, i)) {
                // A command goes on in the next line after a backslash.
                while (i < text.size() && text[i] != '\n') {
                    i += text[i] == '\\' && i + 1 < text.size() ? 2u : 1u;
                }
                continue;
            }
            if (c == '{') {
                if (depth++ == 0) {
                    MUTT_TRY(checkBlock(path, text, statement));
                }
            } else if (c == '}') {
                depth = std::max(depth - 1, 0);
                // A function ends here, and everything else with a semicolon.
                if (depth == 0 && isFunction(statement)) {
                    statement.clear();
                }
            } else if (depth == 0 && c == ';') {
                if (isVariable(statement)) {
                    MUTT_TRY(takeVariable(path, lineOf(text, statement.front().start), statement));
                    clear(statement.front().start, i);
                }
                statement.clear();
            } else if (depth == 0) {
                std::size_t end = i + 1;
                if (isNameCharacter(c)) {
                    while (end < text.size() && isNameCharacter(text[end])) {
                        ++end;
                    }
                }
                statement.push_back({std::string_view(text).substr(i, end - i), i});
                i = end - 1;
            }
        }
        return {};
    }

    static bool isLineStart(std::string_view text, std::size_t position) {
        const std::size_t before = text.substr(0, position).find_last_not_of(" \t");
        return before == std::string_view::npos || text[before] == '\n';
    }

    // An attribute such as [numthreads(1, 1, 1)] is not expected here, because a pixel shader has none.
    static bool isFunction(const std::vector<Token>& statement) {
        const auto bracket = std::ranges::find(statement, "(", &Token::text);
        const auto colon = std::ranges::find(statement, ":", &Token::text);
        const auto equals = std::ranges::find(statement, "=", &Token::text);
        return bracket != statement.end() && bracket < colon && bracket < equals;
    }

    static bool isVariable(const std::vector<Token>& statement) {
        constexpr std::array<std::string_view, 8> others{"static", "typedef", "struct", "class",
                                                         "enum",   "using",   "namespace", "groupshared"};
        return statement.size() > 1 && std::ranges::find(others, statement.front().text) == others.end() &&
               !isFunction(statement);
    }

    Result<void> checkBlock(const std::string& path, std::string_view text, const std::vector<Token>& statement) {
        if (statement.empty()) {
            return {};
        }
        const std::string_view first = statement.front().text;
        if (first == "cbuffer" || first == "tbuffer") {
            return mistake(path, lineOf(text, statement.front().start),
                           "values for materials are declared on their own, such as \"float amount;\"");
        }
        if (isFunction(statement)) {
            hasShade_ = hasShade_ || std::ranges::any_of(statement, [](const Token& token) {
                return token.text == "shade";
            });
        }
        return {};
    }

    Result<void> takeVariable(const std::string& path, int line, const std::vector<Token>& statement) {
        std::size_t next = statement.front().text == "uniform" ? 1 : 0;
        const std::string_view type = statement[next++].text;
        const int components = type == "float" || type == "float1" ? 1
                               : type == "float2"                  ? 2
                               : type == "float3"                  ? 3
                               : type == "float4"                  ? 4
                                                                   : 0;
        if (components == 0 && type != "Texture2D") {
            return mistake(path, line,
                           std::format("a material cannot set a value of the type {}. Use float, float2, float3, float4, "
                                       "or Texture2D, or put \"static\" in front of a value that never changes",
                                       type));
        }
        for (;; ++next) {
            if (next >= statement.size() || !isNameCharacter(statement[next].text.front())) {
                return mistake(path, line, std::format("expected a name after {}", type));
            }
            MUTT_TRY(addVariable(path, line, std::string(statement[next].text), components));
            if (++next == statement.size()) {
                return {};
            }
            if (statement[next].text == "=") {
                return mistake(path, line,
                               "the material gives a value its content. Put \"static const\" in front of one that never "
                               "changes");
            }
            if (statement[next].text != ",") {
                return mistake(path, line, std::format("\"{}\" is not possible for a value of a material",
                                                       statement[next].text));
            }
        }
    }

    Result<void> addVariable(const std::string& path, int line, std::string name, int components) {
        auto& [kind, values, size, textures] = inputs_;
        // A file can be included more than once.
        if (const ShaderValue* known = inputs_.find(name); known && known->components == components) {
            return {};
        }
        const bool isTexture = std::ranges::find(textures, name) != textures.end();
        if (isTexture && components == 0) {
            return {};
        }
        if (isTexture || inputs_.find(name)) {
            return mistake(path, line, std::format("\"{}\" is declared twice", name));
        }
        if (components == 0) {
            if (textures.size() == ShaderInputs::mostTextures) {
                return mistake(path, line,
                               std::format("a shader can have at most {} textures", ShaderInputs::mostTextures));
            }
            textures.push_back(std::move(name));
            return {};
        }
        const auto bytes = static_cast<std::uint32_t>(components) * 4;
        std::uint32_t offset = size;
        if (offset % 16 + bytes > 16) {  // a value does not cross such a border
            offset = (offset + 15) / 16 * 16;
        }
        if (offset + bytes > ShaderInputs::largestSize) {
            return mistake(path, line, std::format("the values of a shader can have at most {} bytes",
                                                   ShaderInputs::largestSize));
        }
        size = offset + bytes;
        values.push_back({std::move(name), components, offset});
        return {};
    }

    const ReadInclude& read_;
    std::string code_;
    std::optional<ShaderKind> kind_;
    bool hasShade_ = false;
    ShaderInputs inputs_;
    std::set<std::string> once_;
};

}  // namespace

const ShaderValue* ShaderInputs::find(std::string_view name) const {
    const auto it = std::ranges::find(values, name, &ShaderValue::name);
    return it != values.end() ? &*it : nullptr;
}

// "../noise.hlsli" in "res://shaders/flash.hlsl" is "res://noise.hlsli". Empty if it leaves the project.
std::string includedPath(const std::string& from, std::string_view name) {
    constexpr std::string_view root = "res://";
    std::string whole(name);
    if (!name.starts_with(root)) {
        whole = from.substr(0, from.rfind('/') + 1) + whole;
    }
    std::vector<std::string_view> parts;
    std::string_view rest = std::string_view(whole).substr(root.size());
    while (!rest.empty()) {
        const std::size_t end = rest.find('/');
        const std::string_view part = rest.substr(0, end);
        rest = end == std::string_view::npos ? std::string_view() : rest.substr(end + 1);
        if (part == "..") {
            if (parts.empty()) {
                return {};
            }
            parts.pop_back();
        } else if (!part.empty() && part != ".") {
            parts.push_back(part);
        }
    }
    std::string path(root);
    for (std::size_t i = 0; i < parts.size(); ++i) {
        path += i > 0 ? "/" : "";
        path += parts[i];
    }
    return path;
}

std::vector<std::string> shaderIncludes(std::string_view text) {
    const std::string clean = withoutComments(text);
    std::vector<std::string> names;
    for (std::size_t start = 0; start < clean.size();) {
        const std::size_t end = std::min(clean.find('\n', start), clean.size());
        const auto name = includedName(std::string_view(clean).substr(start, end - start));
        start = end + 1;
        if (name && !name->starts_with("mutt/")) {
            names.emplace_back(*name);
        }
    }
    return names;
}

Result<ShaderSource> prepareShader(const std::string& path, std::string_view text, const ReadInclude& read) {
    return Preparer(read).prepare(path, text);
}

}  // namespace mutt::dalmatian
