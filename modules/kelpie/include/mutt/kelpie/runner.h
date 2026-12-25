#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "mutt/basenji/result.h"
#include "mutt/beagle/log.h"
#include "mutt/corgi/module.h"

// The program mutt_mcp. See docs/specs/kelpie.md §1.

namespace mutt::kelpie {

struct ProgramArguments {
    std::string project;
    bool readOnly = false;
    std::string gpu;  // empty for the usual one, or "none"
    beagle::Severity logLevel = beagle::Severity::Info;
};
Result<ProgramArguments> parseArguments(const std::vector<std::string>& arguments);

// What a program with its own C++ code adds.
struct Host {
    std::function<std::vector<std::unique_ptr<corgi::Module>>()> modules{};
};

// Answers messages from standard input until it is closed, and returns the exit code. The arguments do not include the
// name of the program.
int runServer(const std::vector<std::string>& arguments, Host host = {});

}  // namespace mutt::kelpie
