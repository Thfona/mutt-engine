#pragma once

#include <cstddef>
#include <string>

#include "mutt/basenji/result.h"

namespace mutt {

class Engine;

struct AssetCheck {
    std::size_t checked = 0;
    std::size_t failed = 0;
};
// Loads every asset of the project, and checks every script. Mistakes are logged.
AssetCheck checkAssets(Engine& engine);

// Reads a script again and runs its file, but none of its functions, to find mistakes in the code and in what it declares.
Result<void> checkScript(Engine& engine, const std::string& path);

}  // namespace mutt
