#include "import_file.h"

#include <cstdint>
#include <format>
#include <string_view>

#include "mutt/collie/value.h"
#include "mutt/labrador/import.h"

namespace mutt::labrador {
namespace {

constexpr std::string_view signature = "MUTTIMPT";
constexpr std::string_view format = "mutt.import";
constexpr int formatVersion = 1;

std::string_view asText(std::span<const std::byte> bytes) {
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

}  // namespace

Result<std::vector<std::byte>> ImportContext::read(const std::string& path) {
    auto bytes = read_(path);
    files_.insert_or_assign(path, bytes ? contentHash(*bytes) : std::string());
    return bytes;
}

Result<std::string> ImportContext::workFolder() {
    if (folder_.empty()) {
        MUTT_TRY_ASSIGN(folder_, makeFolder_());
    }
    return folder_;
}

std::string contentHash(std::span<const std::byte> bytes) {
    std::uint64_t hash = 14695981039346656037ull;
    for (const std::byte value : bytes) {
        hash = (hash ^ std::to_integer<std::uint64_t>(value)) * 1099511628211ull;
    }
    return std::format("{:016x}{:x}", hash, bytes.size());
}

bool isImportFile(std::span<const std::byte> bytes) { return asText(bytes).starts_with(signature); }

// The signature, a line of JSON that describes the content, a zero, and the content.
Result<std::vector<std::byte>> writeImportFile(const ImportFile& file) {
    collie::Object header = collie::makeFile(format, formatVersion);
    header.set("importer", file.importer);
    header.set("importerVersion", file.version);
    if (!file.source.empty()) {
        header.set("source", file.source);
        header.set("settings", file.settings);
        collie::Array files;
        for (const auto& [path, hash] : file.files) {
            collie::Object entry;
            entry.set("path", path);
            entry.set("hash", hash);
            files.emplace_back(std::move(entry));
        }
        header.set("files", std::move(files));
    }
    header.set("content", contentHash(file.content));
    MUTT_TRY_ASSIGN(const std::string text, collie::write(std::move(header)));
    const auto start = std::as_bytes(std::span(signature));
    const auto description = std::as_bytes(std::span(text));
    std::vector<std::byte> bytes(start.begin(), start.end());
    bytes.insert(bytes.end(), description.begin(), description.end());
    bytes.push_back(std::byte{0});
    bytes.insert(bytes.end(), file.content.begin(), file.content.end());
    return bytes;
}

Result<ImportFile> readImportFile(std::span<const std::byte> bytes) {
    const Error damaged(ErrorCode::InvalidData, "the imported file is damaged");
    const std::string_view text = asText(bytes);
    const std::size_t end = text.find('\0');
    if (!isImportFile(bytes) || end == std::string_view::npos) {
        return damaged;
    }
    MUTT_TRY_ASSIGN(const collie::Object header,
                    collie::parseFile(text.substr(signature.size(), end - signature.size()), format, formatVersion));
    const auto textOf = [](const collie::Object& object, std::string_view name) {
        const collie::Value* value = object.find(name);
        return value && value->asString() ? *value->asString() : std::string();
    };
    ImportFile file;
    file.importer = textOf(header, "importer");
    file.source = textOf(header, "source");
    file.settings = textOf(header, "settings");
    if (const collie::Value* version = header.find("importerVersion"); version && version->asInt()) {
        file.version = static_cast<int>(*version->asInt());
    }
    if (const collie::Value* files = header.find("files"); files && files->asArray()) {
        for (const collie::Value& entry : *files->asArray()) {
            if (const collie::Object* object = entry.asObject()) {
                file.files.insert_or_assign(textOf(*object, "path"), textOf(*object, "hash"));
            }
        }
    }
    const auto content = bytes.subspan(end + 1);
    if (textOf(header, "content") != contentHash(content)) {
        return damaged;
    }
    file.content.assign(content.begin(), content.end());
    return file;
}

}  // namespace mutt::labrador
