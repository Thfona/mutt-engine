#pragma once

#include <cstddef>

namespace mutt {

class Engine;

struct AssetCheck {
    std::size_t checked = 0;
    std::size_t failed = 0;
};
// Loads every asset of the project, and checks the syntax of every script. Mistakes are logged.
AssetCheck checkAssets(Engine& engine);

}  // namespace mutt
