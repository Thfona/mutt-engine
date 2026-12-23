#include "mutt/basenji/id.h"

#include <random>

namespace mutt::basenji {
namespace {

std::uint64_t randomBits() {
    thread_local std::mt19937_64 generator = [] {
        std::random_device device;
        std::seed_seq seed{device(), device(), device(), device(), device(), device(), device(), device()};
        return std::mt19937_64(seed);
    }();
    return generator();
}

void appendHex(std::string& out, std::uint64_t value) {
    constexpr char digits[] = "0123456789abcdef";
    for (int shift = 60; shift >= 0; shift -= 4) {
        out.push_back(digits[(value >> shift) & 0xF]);
    }
}

std::optional<std::uint64_t> parseHex(std::string_view text) {
    std::uint64_t value = 0;
    for (char c : text) {
        value <<= 4;
        if (c >= '0' && c <= '9') {
            value |= static_cast<std::uint64_t>(c - '0');
        } else if (c >= 'a' && c <= 'f') {
            value |= static_cast<std::uint64_t>(c - 'a' + 10);
        } else {
            return std::nullopt;
        }
    }
    return value;
}

}  // namespace

Id64 Id64::random() {
    Id64 id;
    while (!id) {
        id.value = randomBits();
    }
    return id;
}

std::optional<Id64> Id64::parse(std::string_view text) {
    if (text.size() != 16) {
        return std::nullopt;
    }
    auto value = parseHex(text);
    return value ? std::optional(Id64{*value}) : std::nullopt;
}

std::string Id64::toString() const {
    std::string text;
    text.reserve(16);
    appendHex(text, value);
    return text;
}

Id128 Id128::random() {
    Id128 id;
    while (!id) {
        id = {randomBits(), randomBits()};
    }
    return id;
}

std::optional<Id128> Id128::parse(std::string_view text) {
    if (text.size() != 32) {
        return std::nullopt;
    }
    auto high = parseHex(text.substr(0, 16));
    auto low = parseHex(text.substr(16));
    return high && low ? std::optional(Id128{*high, *low}) : std::nullopt;
}

std::string Id128::toString() const {
    std::string text;
    text.reserve(32);
    appendHex(text, high);
    appendHex(text, low);
    return text;
}

}  // namespace mutt::basenji
