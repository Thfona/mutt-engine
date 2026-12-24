#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mutt/labrador/asset_manager.h"
#include "mutt/poodle/clip.h"

namespace mutt::poodle {

// Clips, and when to change between them. See docs/specs/poodle.md §3.1.
class AnimationStates {
public:
    static constexpr const char* assetTypeName = "AnimationStates";

    struct Parameter {
        enum class Kind { Number, Bool, Trigger };
        std::string name;
        Kind kind = Kind::Number;
        double value = 0.0;  // at the start. 1 for true
    };
    struct State {
        std::string name;
        collie::AssetReference clipReference;
        std::optional<std::size_t> speedFrom;  // a parameter
        labrador::AssetRef<Clip> clip;
    };
    struct Condition {
        enum class Test { Equal, NotEqual, Less, LessOrEqual, Greater, GreaterOrEqual };
        std::size_t parameter = 0;
        Test test = Test::Equal;
        double value = 0.0;
        bool holds(double actual) const;
    };
    struct Transition {
        std::optional<std::size_t> from;  // empty for any state except the target
        std::size_t to = 0;
        std::vector<Condition> when;
        bool atEnd = false;  // once the clip has finished
    };
    struct Decoded {
        std::vector<Parameter> parameters;
        std::vector<State> states;  // at least one
        std::vector<Transition> transitions;
        std::size_t start = 0;
    };

    explicit AnimationStates(Decoded data) : data_(std::move(data)) {}

    const std::vector<Parameter>& parameters() const { return data_.parameters; }
    const std::vector<State>& states() const { return data_.states; }
    const std::vector<Transition>& transitions() const { return data_.transitions; }
    std::size_t start() const { return data_.start; }
    std::optional<std::size_t> findParameter(std::string_view name) const;
    std::optional<std::size_t> findState(std::string_view name) const;
    labrador::AssetMemory memoryUse() const;

private:
    Decoded data_;
};

// Reads .states files.
class StatesLoader final : public labrador::AssetLoader<AnimationStates> {
public:
    Result<AnimationStates::Decoded> decode(std::span<const std::byte> bytes, const collie::Value& settings) override;
    labrador::AssetReferences references(const AnimationStates::Decoded& decoded) const override;
    Result<std::unique_ptr<AnimationStates>> finalize(AnimationStates::Decoded decoded,
                                                      labrador::LoadContext& context) override;
};

}  // namespace mutt::poodle
