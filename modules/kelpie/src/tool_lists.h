#pragma once

#include <vector>

#include "mutt/kelpie/tool.h"
#include "mutt/kelpie/workspace.h"

namespace mutt::kelpie {

std::vector<Tool> learningTools(Workspace& workspace);
std::vector<Tool> lookingTools(Workspace& workspace);

}  // namespace mutt::kelpie
