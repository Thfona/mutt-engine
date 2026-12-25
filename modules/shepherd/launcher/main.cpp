#include <windows.h>

#include <string>

// Opens the editor, which is deeper in the folder of the engine. A shortcut would not do, because Windows writes the
// whole path into it, and people can move the folder. See docs/specs/shepherd.md §1.

namespace {

std::wstring ownFolder() {
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size())));
    return path.substr(0, path.find_last_of(L'\\') + 1);
}

// What follows the name of this program, exactly as it was written.
std::wstring ownArguments() {
    const std::wstring line = GetCommandLineW();
    const std::size_t end = line.starts_with(L'"') ? line.find(L'"', 1) : line.find_first_of(L" \t");
    const std::size_t start = end == std::wstring::npos ? end : line.find_first_not_of(L" \t", end + 1);
    return start == std::wstring::npos ? std::wstring() : line.substr(start);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    // The editor writes to the console that this program was started from.
    AttachConsole(ATTACH_PARENT_PROCESS);
    const std::wstring folder = ownFolder();
    // In the folder of the engine, and in that of a build.
    for (const wchar_t* place : {L"bin\\shepherd.exe", L"modules\\shepherd\\shepherd.exe"}) {
        const std::wstring program = folder + place;
        const DWORD attributes = GetFileAttributesW(program.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            continue;
        }
        const std::wstring arguments = ownArguments();
        std::wstring line = L"\"" + program + L"\" " + arguments;
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process{};
        if (!CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup,
                            &process)) {
            break;
        }
        DWORD code = 0;
        if (!arguments.empty()) {
            // Whoever gives options may want to know how it ended.
            WaitForSingleObject(process.hProcess, INFINITE);
            GetExitCodeProcess(process.hProcess, &code);
        }
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        return static_cast<int>(code);
    }
    MessageBoxW(nullptr,
                L"The editor could not be started. It should be in the folder \"bin\" beside this program. Unpack the "
                L"whole download, and keep its files together.",
                L"Mutt", MB_OK | MB_ICONERROR);
    return 1;
}
