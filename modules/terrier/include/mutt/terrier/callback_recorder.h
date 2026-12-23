#pragma once

#include <memory>
#include <string>
#include <vector>

#include "mutt/corgi/module.h"

namespace mutt::terrier {

// Records lifecycle callbacks and frame phases for the ordering tests. It adds a component called CallbackRecorder,
// which writes lines such as "Player OnUpdate". Phases are written as "[Update]".
class CallbackRecorder {
public:
    // Passed to HeadlessOptions::modules.
    std::unique_ptr<corgi::Module> module();
    void recordPhases(corgi::World& world);
    // The lines since the last call.
    std::vector<std::string> take();

private:
    std::shared_ptr<std::vector<std::string>> lines_ = std::make_shared<std::vector<std::string>>();
};

}  // namespace mutt::terrier
