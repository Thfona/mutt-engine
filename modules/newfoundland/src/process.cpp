#include "mutt/newfoundland/process.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <memory>

#ifdef _WIN32
#include <windows.h>
#endif

namespace mutt::newfoundland {
namespace {

Error processError(const std::string& what) { return Error(ErrorCode::Io, what + ": " + SDL_GetError()); }

}  // namespace

Result<ProgramResult> runProgram(const std::vector<std::string>& arguments) {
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
    std::size_t size = 0;
    void* data = SDL_ReadProcess(process.get(), &size, &result.exitCode);
    if (!data) {
        return processError("could not read the output of " + arguments.front());
    }
    result.output.assign(static_cast<const char*>(data), size);
    SDL_free(data);
    return result;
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
