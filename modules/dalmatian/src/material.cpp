#include "mutt/dalmatian/material.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>
#include <optional>
#include <vector>

#include "mutt/beagle/log.h"
#include "mutt/dalmatian/renderer2d.h"

namespace mutt::dalmatian {
namespace {

using collie::Value;

constexpr std::string_view expected = "a number, a colour, or a list of up to four numbers";

Result<MaterialValue> ofNumbers(const std::vector<std::optional<double>>& numbers) {
    if (numbers.empty() || numbers.size() > 4 || std::ranges::any_of(numbers, [](const auto& number) {
            return !number || !std::isfinite(static_cast<float>(*number));
        })) {
        return Error(ErrorCode::InvalidArgument, std::format("it must be {}", expected));
    }
    MaterialValue value{.count = static_cast<int>(numbers.size())};
    for (std::size_t i = 0; i < numbers.size(); ++i) {
        value.numbers[i] = static_cast<float>(*numbers[i]);
    }
    return value;
}

std::optional<double> numberOf(const collie::Var& value) {
    if (const auto* whole = value.get<std::int64_t>()) {
        return static_cast<double>(*whole);
    }
    const auto* number = value.get<double>();
    return number ? std::optional(*number) : std::nullopt;
}

void write(const MaterialValues& values, const ShaderInputs& inputs, std::vector<std::byte>& bytes) {
    for (const ShaderValue& input : inputs.values) {
        if (const auto it = values.find(input.name); it != values.end() && it->second.fits(input.components)) {
            std::memcpy(bytes.data() + input.offset, it->second.numbers.data(),
                        static_cast<std::size_t>(input.components) * sizeof(float));
        }
    }
}

}  // namespace

MaterialValue MaterialValue::of(Color color) {
    return {{color.r * color.a, color.g * color.a, color.b * color.a, color.a}, 4, true};
}

Result<MaterialValue> MaterialValue::read(const Value& value) {
    if (const std::string* text = value.asString()) {
        const auto color = Color::parse(*text);
        return color ? Result<MaterialValue>(of(*color))
                     : Error(ErrorCode::InvalidData, std::format("\"{}\" is not a colour", *text));
    }
    const auto number = [](const Value& item) { return item.isNumber() ? std::optional(item.number()) : std::nullopt; };
    std::vector<std::optional<double>> numbers;
    if (const collie::Array* list = value.asArray()) {
        std::ranges::transform(*list, std::back_inserter(numbers), number);
    } else {
        numbers.push_back(number(value));
    }
    return ofNumbers(numbers);
}

Result<MaterialValue> MaterialValue::from(const collie::Var& value) {
    if (const Color* color = value.get<Color>()) {
        return of(*color);
    }
    if (const Vec2* point = value.get<Vec2>()) {
        return ofNumbers({point->x, point->y});
    }
    std::vector<std::optional<double>> numbers;
    if (const collie::VarList* list = value.get<collie::VarList>()) {
        std::ranges::transform(*list, std::back_inserter(numbers), numberOf);
    } else {
        numbers.push_back(numberOf(value));
    }
    return ofNumbers(numbers);
}

// --- MaterialAsset -----------------------------------------------------------------------------------------------

ShaderUse MaterialAsset::useWith(const MaterialValues& changes) const {
    ShaderUse use = use_;
    if (const Shader* shader = shader_.get()) {
        write(changes, shader->inputs(), use.values);
    }
    return use;
}

MaterialLoader::~MaterialLoader() {
    if (white_ != TextureId::None) {
        gpu_.destroyTexture(white_);
    }
}

Result<MaterialAsset::Decoded> MaterialLoader::decode(std::span<const std::byte> bytes, const Value&) {
    const std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    MUTT_TRY_ASSIGN(const collie::Object file, collie::parseFile(text, "mutt.material", 1));
    MaterialAsset::Decoded decoded;
    const Value* shader = file.find("shader");
    if (!shader) {
        return Error(ErrorCode::InvalidData, "it names no shader");
    }
    auto reference = collie::readAssetReference(*shader);
    if (!reference) {
        return std::move(reference).error().withContext("shader");
    }
    decoded.shader = std::move(reference).value();
    if (const Value* blend = file.find("blend")) {
        const std::string* name = blend->asString();
        if (!name || (*name != "normal" && *name != "add")) {
            return Error(ErrorCode::InvalidData, "blend must be \"normal\" or \"add\"");
        }
        decoded.blend = *name == "add" ? Blend::Add : Blend::Alpha;
    }
    const auto objectIn = [&](std::string_view name) -> Result<const collie::Object*> {
        const Value* value = file.find(name);
        if (value && !value->asObject()) {
            return Error(ErrorCode::InvalidData, std::format("{} must be an object", name));
        }
        return value ? value->asObject() : nullptr;
    };
    MUTT_TRY_ASSIGN(const collie::Object* values, objectIn("values"));
    if (values) {
        for (const auto& [name, value] : *values) {
            auto read = MaterialValue::read(value);
            if (!read) {
                return std::move(read).error().withContext("values." + name);
            }
            decoded.values.insert_or_assign(name, *read);
        }
    }
    MUTT_TRY_ASSIGN(const collie::Object* textures, objectIn("textures"));
    if (textures) {
        for (const auto& [name, value] : *textures) {
            if (value.isNull()) {
                continue;
            }
            auto texture = collie::readAssetReference(value);
            if (!texture) {
                return std::move(texture).error().withContext("textures." + name);
            }
            decoded.textures.insert_or_assign(name, std::move(texture).value());
        }
    }
    return decoded;
}

labrador::AssetReferences MaterialLoader::references(const MaterialAsset::Decoded& decoded) const {
    labrador::AssetReferences references{.assets = {decoded.shader}};
    for (const auto& [name, reference] : decoded.textures) {
        references.assets.push_back(reference);
    }
    return references;
}

Result<std::unique_ptr<MaterialAsset>> MaterialLoader::finalize(MaterialAsset::Decoded decoded,
                                                                labrador::LoadContext& context) {
    if (white_ == TextureId::None) {
        constexpr std::uint32_t pixel = 0xFFFFFFFF;
        MUTT_TRY_ASSIGN(white_, gpu_.createTexture({.size = {1, 1}}));
        MUTT_TRY(gpu_.updateTexture(white_, 0, 0, {1, 1}, std::as_bytes(std::span(&pixel, 1))));
    }
    auto material = std::make_unique<MaterialAsset>();
    material->blend_ = decoded.blend;
    material->shader_ = context.load<Shader>(decoded.shader);
    const Shader* shader = material->shader_.get();
    if (!shader) {
        return material;  // the reason is in the log already
    }
    const ShaderInputs& inputs = shader->inputs();
    for (const auto& [name, value] : decoded.values) {
        const ShaderValue* input = inputs.find(name);
        if (!input) {
            MUTT_LOG_WARN("dalmatian", "{}: {} has no value \"{}\"", context.path(), material->shader_.path(), name);
        } else if (!value.fits(input->components)) {
            MUTT_LOG_WARN("dalmatian", "{}: \"{}\" has {} numbers, but {} needs {}", context.path(), name, value.count,
                          material->shader_.path(), input->components);
        }
    }
    for (const auto& [name, reference] : decoded.textures) {
        if (std::ranges::find(inputs.textures, name) == inputs.textures.end()) {
            MUTT_LOG_WARN("dalmatian", "{}: {} has no texture \"{}\"", context.path(), material->shader_.path(), name);
        }
    }
    // Buffers of shaders have whole rows of 16 bytes.
    material->use_.values.resize((inputs.size + 15) / 16 * 16);
    write(decoded.values, inputs, material->use_.values);
    for (const std::string& name : inputs.textures) {
        ShaderTexture used{.texture = white_};
        if (const auto it = decoded.textures.find(name); it != decoded.textures.end()) {
            const auto texture = context.load<Texture>(it->second);
            if (texture) {
                MUTT_TRY_ASSIGN(const TextureId whole, texture->whole());
                used = {whole, texture->filter(), texture->wrap()};
            }
            material->textures_.push_back(texture);
        }
        material->use_.textures.push_back(used);
    }
    return material;
}

// --- MaterialChoice ----------------------------------------------------------------------------------------------

void MaterialChoice::setAsset(labrador::AssetRef<MaterialAsset> asset) {
    if (asset != asset_) {
        changes_.clear();
    }
    asset_ = std::move(asset);
}

Result<void> MaterialChoice::setValue(const std::string& name, const collie::Var& value) {
    if (!asset_.slot()) {
        return Error(ErrorCode::InvalidArgument, std::format("\"{}\" cannot be set without a material", name));
    }
    auto read = MaterialValue::from(value);
    if (!read) {
        return Error(ErrorCode::InvalidArgument, std::format("\"{}\" must be {}, not {}", name, expected,
                                                             value.typeName()));
    }
    // A shader that did not load has been reported already.
    if (const Shader* shader = asset_ ? asset_->shader() : nullptr) {
        const ShaderValue* input = shader->inputs().find(name);
        if (!input) {
            return Error(ErrorCode::NotFound, std::format("the shader of {} has no value \"{}\"", asset_.path(), name));
        }
        if (!read->fits(input->components)) {
            return Error(ErrorCode::InvalidArgument, std::format("\"{}\" needs {} numbers, but was given {}", name,
                                                                 input->components, read->count));
        }
    }
    const auto [it, isNew] = changes_.try_emplace(name, *read);
    outdated_ = outdated_ || isNew || it->second != *read;
    it->second = *read;
    return {};
}

void MaterialChoice::apply(Material& material, const Renderer2D& renderer) const {
    if (!asset_.slot()) {
        return;
    }
    const Shader* shader = asset_ ? asset_->shader() : nullptr;
    if (!shader || shader->inputs().kind != ShaderKind::Sprite) {
        if (shader) {
            beagle::logger().writeRepeating(
                "dalmatian.material." + asset_.path(), beagle::Severity::Error, "dalmatian",
                std::format("{} is a full-screen effect, so it cannot draw a sprite", asset_.path()));
        }
        material.program = renderer.missingMaterial();
        return;
    }
    material.program = shader->program();
    material.blend = asset_->blend();
    if (changes_.empty()) {
        material.use = &asset_->use();
        return;
    }
    if (outdated_ || version_ != asset_.version()) {
        own_ = asset_->useWith(changes_);
        version_ = asset_.version();
        outdated_ = false;
    }
    material.use = &own_;
}

}  // namespace mutt::dalmatian
