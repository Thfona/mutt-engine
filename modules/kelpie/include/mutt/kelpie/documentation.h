#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "mutt/basenji/result.h"

// The manual and the Lua reference, which are built into the program. See docs/specs/kelpie.md §3.1.

namespace mutt::kelpie {

struct DocumentationPage {
    std::string_view name;  // "scripting"
    std::string_view text;  // Markdown
};

class Documentation {
public:
    explicit Documentation(std::span<const DocumentationPage> pages);

    struct Section {
        std::string_view page;
        std::string heading;
        int level = 1;          // of the heading
        std::string_view text;  // with the heading, up to the next heading of any level
    };
    const std::vector<Section>& sections() const { return sections_; }

    // The sections that contain every word, with the best ones first. Upper and lower case are the same.
    std::vector<const Section*> search(std::string_view text) const;
    // A page or a section with those below it. If it is too long, only its beginning and a list of its headings.
    // Without a page, the list of pages.
    Result<std::string> read(std::string_view page, std::string_view heading) const;

private:
    std::vector<DocumentationPage> pages_;
    std::vector<Section> sections_;
};

// The pages of this version.
const Documentation& documentation();

}  // namespace mutt::kelpie
