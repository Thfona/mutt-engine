#include "field_edit.h"

#include <algorithm>

namespace mutt::papillon {

std::string oneLine(const std::string& text) {
    std::string result;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n') {
            continue;
        }
        if (c == '\n' || c == '\r' || c == '\t') {
            result += ' ';
        } else if (static_cast<unsigned char>(c) >= 0x20 && c != 0x7F) {
            result += c;
        }
    }
    return result;
}

FieldEdit::FieldEdit(Handle<corgi::Component> field, Handle<corgi::GameObject> object, std::string text, Stops stops)
    : field_(field),
      object_(object),
      before_(std::move(text)),
      stops_(std::move(stops)),
      caret_(before_.size()),
      anchor_(before_.size()) {}

void FieldEdit::fit(const std::string& text) {
    const auto stops = stops_(text);
    for (std::size_t* place : {&caret_, &anchor_}) {
        const auto next = std::ranges::upper_bound(stops, *place);
        *place = next == stops.begin() ? 0 : *std::prev(next);
    }
}

void FieldEdit::place(std::size_t caret, bool select) {
    caret_ = caret;
    if (!select) {
        anchor_ = caret;
    }
    sinceChange = 0.0f;
}

void FieldEdit::selectAll(const std::string& text) {
    anchor_ = 0;
    caret_ = text.size();
    sinceChange = 0.0f;
}

std::size_t FieldEdit::target(const std::string& text, bool left, bool word, bool isPassword) const {
    const auto stops = stops_(text);
    const auto at = std::ranges::lower_bound(stops, caret_);
    if (at == stops.end() || (left && at == stops.begin()) || (!left && std::next(at) == stops.end())) {
        return caret_;
    }
    if (!word) {
        return left ? *std::prev(at) : *std::next(at);
    }
    if (isPassword) {
        return left ? 0 : text.size();  // where its words are stays secret
    }
    // To the start of a word, or behind the spaces that follow one.
    const auto isSpace = [&](auto place) { return text[*place] == ' '; };
    auto place = at;
    if (left) {
        while (place != stops.begin() && isSpace(std::prev(place))) {
            --place;
        }
        while (place != stops.begin() && !isSpace(std::prev(place))) {
            --place;
        }
        return *place;
    }
    const auto last = std::prev(stops.end());
    while (place != last && !isSpace(place)) {
        ++place;
    }
    while (place != last && isSpace(place)) {
        ++place;
    }
    return *place;
}

void FieldEdit::move(const std::string& text, const vizsla::TextKey& key, bool isPassword) {
    using Kind = vizsla::TextKey::Kind;
    const auto [first, last] = selection();
    if (key.kind == Kind::Home) {
        place(0, key.select);
    } else if (key.kind == Kind::End) {
        place(text.size(), key.select);
    } else if (first != last && !key.select && !key.word) {
        // To the side of what was selected.
        place(key.kind == Kind::Left ? first : last, false);
    } else {
        place(target(text, key.kind == Kind::Left, key.word, isPassword), key.select);
    }
}

std::optional<std::string> FieldEdit::insert(const std::string& text, const std::string& added, int maximum) {
    const auto [first, last] = selection();
    std::string rest = text;
    rest.erase(first, last - first);
    std::string part = oneLine(added);
    if (maximum > 0) {
        const auto length = [&](const std::string& s) { return stops_(s).size() - 1; };
        const auto fits = [&](const std::string& s) {
            return length(std::string(rest).insert(first, s)) <= static_cast<std::size_t>(maximum);
        };
        const auto stops = stops_(part);
        for (std::size_t i = stops.size(); i-- > 0 && !fits(part);) {
            part.resize(stops[i]);
        }
        if (part.empty() && !oneLine(added).empty()) {
            return std::nullopt;  // the selection stays
        }
    }
    if (part.empty() && first == last) {
        return std::nullopt;
    }
    rest.insert(first, part);
    place(first + part.size(), false);
    return rest;
}

std::optional<std::string> FieldEdit::erase(const std::string& text) {
    const auto [first, last] = selection();
    if (first == last) {
        return std::nullopt;
    }
    std::string rest = text;
    rest.erase(first, last - first);
    place(first, false);
    return rest;
}

std::optional<std::string> FieldEdit::erase(const std::string& text, const vizsla::TextKey& key, bool isPassword) {
    if (caret_ == anchor_) {
        caret_ = target(text, key.kind == vizsla::TextKey::Kind::Backspace, key.word, isPassword);
    }
    return erase(text);
}

}  // namespace mutt::papillon
