#pragma once

#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mutt/collie/value.h"

namespace mutt::collie {

// Converts files of older versions, one version at a time. See docs/specs/collie.md §5.3.
class Migrations {
public:
    // Changes the content of a file from this version to the next one. The "version" entry is updated afterwards.
    // It also runs on other threads, so it must not touch shared state.
    using Step = std::function<Result<void>(Value& file)>;

    // Several modules can each convert their own data for the same version. Their steps run in the order they were added.
    void add(std::string format, int fromVersion, Step step);
    // Fails if a step is missing or fails. The value must be used only if this succeeds.
    Result<void> run(Value& file, std::string_view format, int fromVersion, int toVersion) const;

private:
    std::map<std::pair<std::string, int>, std::vector<Step>> steps_;
};

}  // namespace mutt::collie
