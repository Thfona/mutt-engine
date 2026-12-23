#include "mutt/labrador/virtual_path.h"

#include <algorithm>
#include <array>
#include <format>

namespace mutt::labrador {
namespace {

constexpr std::array<std::pair<Root, std::string_view>, 3> prefixes = {
    {{Root::Res, "res://"}, {Root::User, "user://"}, {Root::Engine, "engine://"}}};

}  // namespace

std::string VirtualPath::toString() const {
    for (const auto& [value, prefix] : prefixes) {
        if (value == root) {
            return std::string(prefix) + relative;
        }
    }
    return relative;
}

Result<VirtualPath> parseVirtualPath(std::string_view text) {
    for (const auto& [root, prefix] : prefixes) {
        if (!text.starts_with(prefix)) {
            continue;
        }
        const std::string_view relative = text.substr(prefix.size());
        std::size_t start = 0;
        while (start <= relative.size()) {
            const std::size_t end = std::min(relative.find('/', start), relative.size());
            const std::string_view part = relative.substr(start, end - start);
            if (part.empty() || part == "." || part == ".." || part.find_first_of("\\:") != std::string_view::npos) {
                return Error(ErrorCode::InvalidArgument,
                             std::format("\"{}\" is not a valid path. Use forward slashes, without \"..\"", text));
            }
            start = end + 1;
        }
        return VirtualPath{root, std::string(relative)};
    }
    return Error(ErrorCode::InvalidArgument,
                 std::format("\"{}\" is not a valid path. It must start with res://, user://, or engine://", text));
}

std::string extensionOf(std::string_view path) {
    const std::size_t slash = path.rfind('/');
    const std::string_view name = slash == std::string_view::npos ? path : path.substr(slash + 1);
    const std::size_t dot = name.rfind('.');
    if (dot == std::string_view::npos) {
        return {};
    }
    std::string extension(name.substr(dot));
    std::ranges::transform(extension, extension.begin(),
                           [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    return extension;
}

}  // namespace mutt::labrador
