#pragma once

#include <algorithm>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "mutt/corgi/component.h"
#include "mutt/vizsla/input_service.h"

namespace mutt::papillon {

// Where the player is in a text while they change it. Offsets are in bytes. Functions that change the text return the new
// one, or nothing if it stays the same.
class FieldEdit {
public:
    // Where the visible characters of a text start, and its end.
    using Stops = std::function<std::vector<std::size_t>(const std::string&)>;

    FieldEdit(Handle<corgi::Component> field, Handle<corgi::GameObject> object, std::string text, Stops stops);

    Handle<corgi::Component> field() const { return field_; }
    Handle<corgi::GameObject> object() const { return object_; }
    // The text at the beginning.
    const std::string& before() const { return before_; }
    std::size_t caret() const { return caret_; }
    std::pair<std::size_t, std::size_t> selection() const { return std::minmax(caret_, anchor_); }

    // Must be called when the text may have been changed by something else.
    void fit(const std::string& text);
    void place(std::size_t caret, bool select);
    void selectAll(const std::string& text);
    void move(const std::string& text, const vizsla::TextKey& key, bool isPassword);
    // As much as there is room for. A maximum of 0 is none.
    std::optional<std::string> insert(const std::string& text, const std::string& added, int maximum);
    // The selection, or what a key removes without one.
    std::optional<std::string> erase(const std::string& text);
    std::optional<std::string> erase(const std::string& text, const vizsla::TextKey& key, bool isPassword);

    vizsla::Composition composition;
    float sinceChange = 0.0f;  // in seconds, for a caret that blinks
    bool dragging = false;

private:
    std::size_t target(const std::string& text, bool left, bool word, bool isPassword) const;

    Handle<corgi::Component> field_;
    Handle<corgi::GameObject> object_;
    std::string before_;
    Stops stops_;
    std::size_t caret_;
    std::size_t anchor_;
};

// One line, without characters that only control a device.
std::string oneLine(const std::string& text);

}  // namespace mutt::papillon
