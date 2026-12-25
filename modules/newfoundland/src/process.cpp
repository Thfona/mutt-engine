#include "mutt/newfoundland/process.h"

#include <SDL3/SDL.h>

#include <array>
#include <chrono>
#include <cstdio>
#include <format>
#include <memory>

#ifdef _WIN32
#include <windows.h>
#endif

namespace mutt::newfoundland {
namespace {

Error processError(const std::string& what) { return Error(ErrorCode::Io, what + ": " + SDL_GetError()); }

}  // namespace

Result<ProgramResult> runProgram(const std::vector<std::string>& arguments, std::chrono::milliseconds limit) {
    if (arguments.empty()) {
        return Error(ErrorCode::InvalidArgument, "no program was given");
    }
    std::vector<const char*> pointers;
    for (const std::string& argument : arguments) {
        pointers.push_back(argument.c_str());
    }
    pointers.push_back(nullptr);
    const SDL_PropertiesID properties = SDL_CreateProperties();
    SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, static_cast<void*>(pointers.data()));
    SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    const std::unique_ptr<SDL_Process, decltype(&SDL_DestroyProcess)> process(
        SDL_CreateProcessWithProperties(properties), &SDL_DestroyProcess);
    SDL_DestroyProperties(properties);
    if (!process) {
        return processError("could not start " + arguments.front());
    }
    ProgramResult result;
    SDL_IOStream* const output = SDL_GetProcessOutput(process.get());
    if (!output) {
        return processError("could not read the output of " + arguments.front());
    }
    // What the program writes has to be read all the time, because otherwise it waits once the pipe is full.
    // Not the clock of SDL, which is not safe to use from several threads before SDL is set up.
    const auto start = std::chrono::steady_clock::now();
    bool isOpen = true;
    while (true) {
        std::array<char, 4096> part;
        while (isOpen) {
            const std::size_t size = SDL_ReadIO(output, part.data(), part.size());
            result.output.append(part.data(), size);
            if (size == 0) {
                isOpen = SDL_GetIOStatus(output) == SDL_IO_STATUS_NOT_READY;
                break;
            }
        }
        if (!isOpen && SDL_WaitProcess(process.get(), false, &result.exitCode)) {
            return result;
        }
        if (std::chrono::steady_clock::now() - start >= limit) {
            SDL_KillProcess(process.get(), true);
            SDL_WaitProcess(process.get(), true, nullptr);
            return Error(ErrorCode::Io, std::format("{} did not end within {} seconds, and was stopped. It wrote:\n{}",
                                                    arguments.front(),
                                                    std::chrono::duration_cast<std::chrono::seconds>(limit).count(),
                                                    result.output));
        }
        SDL_Delay(1);
    }
}

void useConsoleOfParent() {
#ifdef _WIN32
    // The output already goes somewhere, for example into a file.
    const HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    if (output != nullptr && output != INVALID_HANDLE_VALUE) {
        return;
    }
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        std::FILE* unused = nullptr;
        freopen_s(&unused, "CONOUT$", "w", stdout);
        freopen_s(&unused, "CONOUT$", "w", stderr);
    }
#endif
}

}  // namespace mutt::newfoundland
