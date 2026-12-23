#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

// Random identifiers that are written to files as lowercase hex.

namespace mutt::basenji {

struct Id64 {
    std::uint64_t value = 0;

    static Id64 random();
    // Accepts exactly 16 lowercase hex digits.
    static std::optional<Id64> parse(std::string_view text);
    std::string toString() const;

    explicit operator bool() const { return value != 0; }
    friend auto operator<=>(Id64, Id64) = default;
};

struct Id128 {
    std::uint64_t high = 0;
    std::uint64_t low = 0;

    static Id128 random();
    // Accepts exactly 32 lowercase hex digits.
    static std::optional<Id128> parse(std::string_view text);
    std::string toString() const;

    explicit operator bool() const { return high != 0 || low != 0; }
    friend auto operator<=>(Id128, Id128) = default;
};

}  // namespace mutt::basenji

template <>
struct std::hash<mutt::basenji::Id64> {
    std::size_t operator()(mutt::basenji::Id64 id) const noexcept { return std::hash<std::uint64_t>{}(id.value); }
};

template <>
struct std::hash<mutt::basenji::Id128> {
    std::size_t operator()(mutt::basenji::Id128 id) const noexcept {
        return std::hash<std::uint64_t>{}(id.high ^ (id.low * 0x9E3779B97F4A7C15ull));
    }
};

namespace mutt {
using namespace basenji;
}
