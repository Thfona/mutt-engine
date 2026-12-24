#ifdef _WIN32

#define UNICODE
#include <windows.h>

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <string>
#include <vector>

#include "mutt/basenji/id.h"
#include "program_file.h"

using namespace mutt;
using namespace mutt::bernard;

TEST_CASE("the properties and icons of a program can be set again and again") {
    const auto folder = std::filesystem::temp_directory_path() / ("mutt-program-" + Id64::random().toString());
    std::filesystem::create_directories(folder);
    const auto program = folder / "a.exe";
    std::filesystem::copy_file(MUTT_WHIPPET, program);
    const std::vector<std::byte> small(40, std::byte{1});
    const std::vector<std::byte> large(90, std::byte{2});

    REQUIRE(setProgramDetails(program.generic_string(), {.name = "Old", .version = "9", .copyright = {}, .fileName = "a.exe",
                                                         .icons = {{16, small}, {32, small}, {256, large}}}).ok());
    REQUIRE(setProgramDetails(program.generic_string(), {.name = "Bom C\xC3\xA3o", .version = "1.2.3-beta", .copyright = "Me",
                                                         .fileName = "a.exe", .icons = {{16, small}, {256, large}}}).ok());

    DWORD unused = 0;
    std::vector<std::byte> data(GetFileVersionInfoSizeW(program.c_str(), &unused));
    REQUIRE(GetFileVersionInfoW(program.c_str(), 0, static_cast<DWORD>(data.size()), data.data()));
    VS_FIXEDFILEINFO* fixed = nullptr;
    UINT size = 0;
    REQUIRE(VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&fixed), &size));
    CHECK(fixed->dwFileVersionMS == ((1u << 16) | 2u));
    CHECK(fixed->dwFileVersionLS == (3u << 16));
    const auto text = [&](const wchar_t* key) {
        wchar_t* value = nullptr;
        const std::wstring path = std::wstring(L"\\StringFileInfo\\040904b0\\") + key;
        return VerQueryValueW(data.data(), path.c_str(), reinterpret_cast<void**>(&value), &size) ? std::wstring(value)
                                                                                                 : std::wstring();
    };
    CHECK(text(L"FileDescription") == L"Bom C\u00E3o");
    CHECK(text(L"ProductVersion") == L"1.2.3-beta");
    CHECK(text(L"LegalCopyright") == L"Me");

    const HMODULE module = LoadLibraryExW(program.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE);
    REQUIRE(module);
    const auto sizeOf = [&](const wchar_t* type, WORD id) {
        const HRSRC found = FindResourceW(module, MAKEINTRESOURCEW(id), type);
        return found ? SizeofResource(module, found) : 0;
    };
    CHECK(sizeOf(RT_GROUP_ICON, 1) == 6 + 2 * 14);
    CHECK(sizeOf(RT_ICON, 1) == small.size());
    CHECK(sizeOf(RT_ICON, 2) == large.size());
    CHECK(sizeOf(RT_ICON, 3) == 0);  // the third one of before
    FreeLibrary(module);
    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

#endif
