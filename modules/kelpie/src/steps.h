#pragma once

#include <deque>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "mutt/kelpie/workspace.h"
#include "mutt/shepherd/history.h"

// The history of what the tools did to files. See docs/specs/kelpie.md §3.3.

namespace mutt::kelpie {

struct Step {
    std::string name;
    // First the moves and then the texts, as in a command of Shepherd. Paths are seen from the project folder.
    std::vector<shepherd::FileMove> moves{};
    std::vector<shepherd::TextPatch> texts{};
    // New files with what was written into them, and new folders without a text. If someone has worked on a file or put
    // something into a folder, it must not go away.
    std::vector<std::pair<std::string, std::optional<std::string>>> made{};

    // Roughly how much memory it needs, in bytes.
    std::size_t size() const;
};

class Steps {
public:
    explicit Steps(Workspace& workspace) : workspace_(workspace) {}

    // Remembers a step that was carried out.
    void add(Step step);
    // Return the name of the step. One that is not possible any more is forgotten.
    Result<std::string> undo();
    Result<std::string> redo();

private:
    Result<void> checkMade(const Step& step) const;
    Result<void> carryOut(const Step& step, bool forward);
    // What the assistant knows about the files follows the step.
    void follow(const std::vector<shepherd::FileMove>& moves, const std::vector<shepherd::TextPatch>& texts);

    Workspace& workspace_;
    std::deque<Step> done_;
    std::vector<Step> undone_;
};

}  // namespace mutt::kelpie
