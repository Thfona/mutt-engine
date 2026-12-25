#pragma once

#include <chrono>
#include <string>
#include <vector>

#include "mutt/basenji/result.h"

namespace mutt::newfoundland {

struct ProgramResult {
    int exitCode = 0;
    std::string output;  // also what it wrote as errors
};

// Runs a program and waits until it ends. The first argument is its path. A program that takes longer than the limit is
// stopped, which is an error. Any thread may call this.
Result<ProgramResult> runProgram(const std::vector<std::string>& arguments,
                                 std::chrono::milliseconds limit = std::chrono::minutes(10));

// On Windows, a program without a console window writes nothing by default. This makes it write to the console that it
// was started from, if there is one. Does nothing on other systems.
void useConsoleOfParent();

}  // namespace mutt::newfoundland
