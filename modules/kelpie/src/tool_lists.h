#pragma once

#include <vector>

#include "mutt/kelpie/tool.h"
#include "mutt/kelpie/workspace.h"

namespace mutt::kelpie {

std::vector<Tool> learningTools(Workspace& workspace);
std::vector<Tool> lookingTools(Workspace& workspace);
// They share the running game, which the ones that look can read.
std::vector<Tool> runningTools(Workspace& workspace);
// They share the history of their steps.
std::vector<Tool> changingTools(Workspace& workspace);

}  // namespace mutt::kelpie
