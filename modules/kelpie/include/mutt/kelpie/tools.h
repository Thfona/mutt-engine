#pragma once

#include <vector>

#include "mutt/kelpie/tool.h"
#include "mutt/kelpie/workspace.h"

// See docs/specs/kelpie.md §3.

namespace mutt::kelpie {

// Every tool, in a fixed order. The workspace must outlive them. Each one updates it first, and tells what was logged
// while it ran. Those that change the project are left out if it was opened read-only.
std::vector<Tool> makeTools(Workspace& workspace);

}  // namespace mutt::kelpie
