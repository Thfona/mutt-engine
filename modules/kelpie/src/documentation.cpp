#include "mutt/kelpie/documentation.h"

#include <algorithm>
#include <format>
#include <utility>

#include "documentation_pages.h"

namespace mutt::kelpie {
namespace {

constexpr std::size_t maximumText = 20'000;

std::string lower(std::string_view text) {
    std::string result(text);
    for (char& c : result) {
        c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    }
    return result;
}

std::vector<std::string> wordsOf(std::string_view text) {
    std::vector<std::string> words;
    std::string word;
    for (const char c : lower(text) + " ") {
        if (c == ' ' || c == '\t' || c == '\n' || c == ',') {
            if (!word.empty()) {
                words.push_back(std::exchange(word, {}));
            }
        } else {
            word += c;
        }
    }
    return words;
}

std::size_t countOf(std::string_view text, std::string_view word) {
    std::size_t count = 0;
    for (std::size_t i = text.find(word); i != std::string_view::npos; i = text.find(word, i + word.size())) {
        ++count;
    }
    return count;
}

}  // namespace

Documentation::Documentation(std::span<const DocumentationPage> pages) : pages_(pages.begin(), pages.end()) {
    for (const DocumentationPage& page : pages_) {
        std::size_t start = 0;
        std::string heading{page.name};
        int level = 1;
        bool isCode = false;
        const auto finish = [&](std::size_t end) {
            if (end > start) {
                sections_.push_back({page.name, heading, level, page.text.substr(start, end - start)});
            }
            start = end;
        };
        for (std::size_t line = 0; line < page.text.size();) {
            const std::size_t end = std::min(page.text.find('\n', line), page.text.size() - 1) + 1;
            const std::string_view text = page.text.substr(line, end - line);
            if (text.starts_with("```")) {
                isCode = !isCode;
            }
            const std::size_t marks = text.find_first_not_of('#');
            if (!isCode && marks != std::string_view::npos && marks > 0 && text[marks] == ' ') {
                finish(line);
                level = static_cast<int>(marks);
                heading = text.substr(marks + 1);
                heading.erase(heading.find_last_not_of("\r\n ") + 1);
            }
            line = end;
        }
        finish(page.text.size());
    }
}

std::vector<const Documentation::Section*> Documentation::search(std::string_view text) const {
    const std::vector<std::string> words = wordsOf(text);
    std::vector<std::pair<std::size_t, const Section*>> found;
    for (const Section& section : sections_) {
        const std::string content = lower(section.text);
        const std::string heading = lower(section.heading);
        std::size_t score = 0;
        for (const std::string& word : words) {
            const std::size_t count = countOf(content, word);
            if (count == 0) {
                score = 0;
                break;
            }
            // A long section mentions everything somewhere, so repetitions soon stop counting.
            score += std::min<std::size_t>(count, 5) + (heading == word ? 40 : heading.find(word) != std::string::npos ? 20 : 0);
        }
        if (score > 0) {
            found.emplace_back(score, &section);
        }
    }
    std::ranges::stable_sort(found, std::ranges::greater(), [](const auto& item) { return item.first; });
    std::vector<const Section*> sections;
    for (const auto& item : found) {
        sections.push_back(item.second);
    }
    return sections;
}

Result<std::string> Documentation::read(std::string_view page, std::string_view heading) const {
    std::string pages;
    for (const DocumentationPage& listed : pages_) {
        const auto title = std::ranges::find(sections_, listed.name, &Section::page);
        pages += std::format("- {}: {}\n", listed.name, title != sections_.end() ? title->heading : "");
    }
    if (page.empty()) {
        return "The pages of the documentation:\n\n" + pages;
    }
    const auto isPage = [&](const Section& section) { return section.page == page; };
    const auto first = std::ranges::find_if(sections_, isPage);
    if (first == sections_.end()) {
        return Error(ErrorCode::NotFound, std::format("there is no page \"{}\". The pages are:\n\n{}", page, pages));
    }
    const auto last = std::find_if_not(first, sections_.end(), isPage);
    auto start = first;
    if (!heading.empty()) {
        start = std::find_if(first, last, [&](const Section& section) { return lower(section.heading) == lower(heading); });
        if (start == last) {
            std::string headings;
            for (auto it = first; it != last; ++it) {
                headings += "- " + it->heading + "\n";
            }
            return Error(ErrorCode::NotFound,
                         std::format("\"{}\" has no heading \"{}\". Its headings are:\n\n{}", page, heading, headings));
        }
    }
    const auto end = heading.empty() ? last : std::find_if(start + 1, last, [&](const Section& section) {
        return section.level <= start->level;
    });
    std::size_t length = 0;
    for (auto it = start; it != end; ++it) {
        length += it->text.size();
    }
    std::string text;
    if (length <= maximumText) {
        for (auto it = start; it != end; ++it) {
            text += it->text;
        }
        return text;
    }
    text = start->text;
    text += "\nThe rest is too long to show at once. These are the headings below, which can be read one by one:\n\n";
    for (auto it = start + 1; it != end; ++it) {
        text += std::string(static_cast<std::size_t>(std::max(it->level - start->level - 1, 0)) * 2, ' ') + "- " +
                it->heading + "\n";
    }
    return text;
}

const Documentation& documentation() {
    static const Documentation all{std::span<const DocumentationPage>(resources::documentationPages)};
    return all;
}

}  // namespace mutt::kelpie
