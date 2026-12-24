#include "program_file.h"

#ifdef _WIN32

#define UNICODE  // also for the constants of resource types
#include <windows.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <format>
#include <string_view>

namespace mutt::bernard {
namespace {

constexpr WORD neutral = MAKELANGID(LANG_NEUTRAL, SUBLANG_NEUTRAL);
constexpr WORD english = MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US);

std::wstring wide(std::string_view text) {
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring result(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), size);
    return result;
}

// The binary form of resources, as documented for VS_VERSIONINFO and GRPICONDIR. Numbers are little-endian.
class Bytes {
public:
    std::vector<std::byte> data;

    void word(std::uint32_t value) {
        data.push_back(static_cast<std::byte>(value & 0xff));
        data.push_back(static_cast<std::byte>((value >> 8) & 0xff));
    }
    void dword(std::uint32_t value) {
        word(value & 0xffff);
        word(value >> 16);
    }
    void text(std::wstring_view value) {
        for (const wchar_t c : value) {
            word(c);
        }
        word(0);
    }
    void align() {
        while (data.size() % 4 != 0) {
            data.push_back(std::byte{0});
        }
    }
    // A block starts with its own length, which is known at its end.
    template <class Content>
    void block(std::wstring_view key, std::uint32_t valueLength, bool isText, const Content& content) {
        align();
        const std::size_t start = data.size();
        word(0);
        word(valueLength);
        word(isText ? 1 : 0);
        text(key);
        align();
        content();
        const std::size_t length = data.size() - start;
        data[start] = static_cast<std::byte>(length & 0xff);
        data[start + 1] = static_cast<std::byte>((length >> 8) & 0xff);
    }
};

// "1.2.3-beta" is 1.2.3.0.
std::array<std::uint32_t, 4> numbersOf(std::string_view version) {
    std::array<std::uint32_t, 4> numbers{};
    std::size_t part = 0;
    for (const char c : version) {
        if (c == '.' && part + 1 < numbers.size()) {
            ++part;
        } else if (c >= '0' && c <= '9') {
            numbers[part] = (numbers[part] * 10 + static_cast<std::uint32_t>(c - '0')) & 0xffff;
        } else {
            break;
        }
    }
    return numbers;
}

std::vector<std::byte> versionResource(const ProgramDetails& details) {
    const auto numbers = numbersOf(details.version);
    Bytes bytes;
    bytes.block(L"VS_VERSION_INFO", sizeof(VS_FIXEDFILEINFO), false, [&] {
        const std::uint32_t high = (numbers[0] << 16) | numbers[1];
        const std::uint32_t low = (numbers[2] << 16) | numbers[3];
        for (const std::uint32_t value :
             {std::uint32_t{VS_FFI_SIGNATURE}, std::uint32_t{VS_FFI_STRUCVERSION}, high, low, high, low,
              std::uint32_t{VS_FFI_FILEFLAGSMASK}, std::uint32_t{0}, std::uint32_t{VOS_NT_WINDOWS32},
              std::uint32_t{VFT_APP}, std::uint32_t{0}, std::uint32_t{0}, std::uint32_t{0}}) {
            bytes.dword(value);
        }
        bytes.block(L"StringFileInfo", 0, true, [&] {
            bytes.block(L"040904b0", 0, true, [&] {
                const auto add = [&](std::wstring_view key, const std::string& value) {
                    const std::wstring content = wide(value);
                    bytes.block(key, static_cast<std::uint32_t>(content.size() + 1), true, [&] { bytes.text(content); });
                };
                add(L"FileDescription", details.name);
                add(L"FileVersion", details.version);
                add(L"InternalName", details.name);
                add(L"LegalCopyright", details.copyright);
                add(L"OriginalFilename", details.fileName);
                add(L"ProductName", details.name);
                add(L"ProductVersion", details.version);
            });
        });
        bytes.block(L"VarFileInfo", 0, true, [&] {
            bytes.block(L"Translation", 4, false, [&] {
                bytes.word(english);
                bytes.word(1200);  // UTF-16
            });
        });
    });
    return bytes.data;
}

struct Name {
    LPCWSTR type;
    LPCWSTR name;
    WORD language;
};

BOOL CALLBACK addLanguage(HMODULE, LPCWSTR type, LPCWSTR name, WORD language, LONG_PTR list) {
    if (IS_INTRESOURCE(name)) {
        reinterpret_cast<std::vector<Name>*>(list)->push_back({type, name, language});
    }
    return TRUE;
}

BOOL CALLBACK addName(HMODULE module, LPCWSTR type, LPWSTR name, LONG_PTR list) {
    return EnumResourceLanguagesW(module, type, name, addLanguage, list);
}

// The icons and properties that the program has already.
std::vector<Name> existing(const std::wstring& path) {
    std::vector<Name> names;
    if (const HMODULE module = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE)) {
        for (const LPCWSTR type : {RT_ICON, RT_GROUP_ICON, RT_VERSION}) {
            EnumResourceNamesW(module, type, addName, reinterpret_cast<LONG_PTR>(&names));
        }
        FreeLibrary(module);
    }
    return names;
}

}  // namespace

Result<void> setProgramDetails(const std::string& path, const ProgramDetails& details) {
    const std::wstring file = wide(path);
    const auto failed = [&] {
        return Error(ErrorCode::Io, std::format("could not change the icon and details of {}: error {}", path,
                                                GetLastError()));
    };
    const std::vector<Name> old = existing(file);
    const HANDLE update = BeginUpdateResourceW(file.c_str(), FALSE);
    if (!update) {
        return failed();
    }
    bool ok = true;
    for (const Name& name : old) {
        ok = ok && UpdateResourceW(update, name.type, name.name, name.language, nullptr, 0);
    }
    const auto set = [&](LPCWSTR type, WORD name, WORD language, const std::vector<std::byte>& data) {
        ok = ok && UpdateResourceW(update, type, MAKEINTRESOURCEW(name), language, const_cast<std::byte*>(data.data()),
                                   static_cast<DWORD>(data.size()));
    };
    Bytes group;
    group.word(0);
    group.word(1);
    group.word(static_cast<std::uint32_t>(details.icons.size()));
    WORD id = 0;
    for (const ProgramDetails::Icon& icon : details.icons) {
        ++id;
        // A size of 256 is written as 0.
        group.word(static_cast<std::uint32_t>((icon.size & 0xff) | ((icon.size & 0xff) << 8)));
        group.word(0);
        group.word(1);
        group.word(32);
        group.dword(static_cast<std::uint32_t>(icon.png.size()));
        group.word(id);
        set(RT_ICON, id, neutral, icon.png);
    }
    if (id > 0) {
        set(RT_GROUP_ICON, 1, neutral, group.data);
    }
    set(RT_VERSION, 1, english, versionResource(details));
    if (!ok) {
        Error error = failed();
        EndUpdateResourceW(update, TRUE);
        return error;
    }
    if (!EndUpdateResourceW(update, FALSE)) {
        return failed();
    }
    return {};
}

}  // namespace mutt::bernard

#else

namespace mutt::bernard {

Result<void> setProgramDetails(const std::string&, const ProgramDetails&) { return {}; }

}  // namespace mutt::bernard

#endif
