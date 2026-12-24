#include "mutt/labrador/archive.h"

#include <array>
#include <format>
#include <set>
#include <span>
#include <utility>

#include "mutt/collie/value.h"

namespace mutt::labrador {
namespace {

using newfoundland::FileSystem;

constexpr std::string_view signature = "MUTTPACK";
constexpr std::uint32_t archiveVersion = 1;
constexpr std::uint64_t headerSize = 32;
constexpr std::uint64_t alignment = 16;

constexpr std::uint64_t aligned(std::uint64_t position) { return (position + alignment - 1) / alignment * alignment; }

// Little-endian on every platform.
void put(std::vector<std::byte>& bytes, std::uint64_t value, int size) {
    for (int i = 0; i < size; ++i) {
        bytes.push_back(static_cast<std::byte>((value >> (8 * i)) & 0xff));
    }
}

std::uint64_t take(std::span<const std::byte> bytes, std::size_t at, std::size_t size) {
    std::uint64_t value = 0;
    for (std::size_t i = 0; i < size; ++i) {
        value |= std::to_integer<std::uint64_t>(bytes[at + i]) << (8 * i);
    }
    return value;
}

std::string_view asText(std::span<const std::byte> bytes) {
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

Error damaged(std::string_view what) {
    return Error(ErrorCode::InvalidData, std::format("the archive is damaged or incomplete: {}", what));
}

}  // namespace

Result<Archive> Archive::open(const FileSystem& files, std::string path) {
    Archive archive;
    auto result = [&]() -> Result<void> {
        const auto stamp = files.stamp(path);
        if (!stamp) {
            return Error(ErrorCode::NotFound, "file not found");
        }
        if (stamp->size < headerSize) {
            return damaged("it is too short");
        }
        MUTT_TRY_ASSIGN(const std::vector<std::byte> header, files.readPart(path, 0, headerSize));
        if (asText(header).substr(0, signature.size()) != signature) {
            return Error(ErrorCode::InvalidData, "it is not an archive of a game");
        }
        const std::uint64_t version = take(header, 8, 4);
        if (version != archiveVersion) {
            return Error(ErrorCode::UnsupportedVersion,
                         std::format("it has version {}, but only {} is supported", version, archiveVersion));
        }
        const std::uint64_t indexPosition = take(header, 16, 8);
        const std::uint64_t indexSize = take(header, 24, 8);
        // Subtracting cannot overflow, unlike adding numbers from a damaged file.
        if (indexPosition < headerSize || indexPosition > stamp->size || indexSize != stamp->size - indexPosition) {
            return damaged("the list of files is not where it should be");
        }
        MUTT_TRY_ASSIGN(const std::vector<std::byte> bytes, files.readPart(path, indexPosition, indexSize));
        MUTT_TRY_ASSIGN(const collie::Object index, collie::parseFile(asText(bytes), "mutt.pack", 1));
        const collie::Value* list = index.find("files");
        if (!list || !list->asArray()) {
            return damaged("it has no list of files");
        }
        for (const collie::Value& item : *list->asArray()) {
            const collie::Object* fields = item.asObject();
            const collie::Value* name = fields ? fields->find("path") : nullptr;
            const collie::Value* position = fields ? fields->find("position") : nullptr;
            const collie::Value* size = fields ? fields->find("size") : nullptr;
            if (!name || !name->asString() || !position || !position->asInt() || !size || !size->asInt()) {
                return damaged("a file has no path, position, or size");
            }
            if (*position->asInt() < static_cast<std::int64_t>(headerSize) || *size->asInt() < 0 ||
                static_cast<std::uint64_t>(*position->asInt()) > indexPosition ||
                static_cast<std::uint64_t>(*size->asInt()) >
                    indexPosition - static_cast<std::uint64_t>(*position->asInt())) {
                return damaged(std::format("\"{}\" is outside of it", *name->asString()));
            }
            archive.places_.insert_or_assign(*name->asString(),
                                             Place{static_cast<std::uint64_t>(*position->asInt()),
                                                   static_cast<std::uint64_t>(*size->asInt())});
        }
        MUTT_TRY_ASSIGN(archive.index_, AssetIndex::fromObject(index));
        return {};
    }();
    if (!result) {
        return std::move(result).error().withContext("could not open " + path);
    }
    archive.files_ = &files;
    archive.path_ = std::move(path);
    return archive;
}

Result<std::uint64_t> Archive::sizeOf(std::string_view path) const {
    const auto it = places_.find(path);
    if (it == places_.end()) {
        return Error(ErrorCode::NotFound, "file not found");
    }
    return it->second.size;
}

Result<std::vector<std::byte>> Archive::read(std::string_view path) const {
    const auto it = places_.find(path);
    if (it == places_.end()) {
        return Error(ErrorCode::NotFound, "file not found");
    }
    return files_->readPart(path_, it->second.position, it->second.size);
}

Result<std::string> Archive::readText(std::string_view path) const {
    MUTT_TRY_ASSIGN(const std::vector<std::byte> bytes, read(path));
    return std::string(asText(bytes));
}

Result<void> writeArchive(const FileSystem& files, const std::string& path, const std::vector<ArchiveSource>& sources,
                          const AssetIndex& index, const std::function<bool(std::size_t)>& proceed) {
    // The sizes are known before anything is written, so the header can come first.
    std::vector<std::uint64_t> sizes;
    std::set<std::string_view> names;
    collie::Array list;
    std::uint64_t position = headerSize;
    for (const ArchiveSource& source : sources) {
        std::uint64_t size = source.text.size();
        if (!source.file.empty()) {
            const auto stamp = files.stamp(source.file);
            if (!stamp) {
                return Error(ErrorCode::NotFound, std::format("{} does not exist", source.file));
            }
            size = stamp->size;
        }
        if (!names.insert(source.path).second) {
            return Error(ErrorCode::AlreadyExists, std::format("\"{}\" is listed twice", source.path));
        }
        collie::Object item;
        item.set("path", source.path);
        item.set("position", static_cast<std::int64_t>(position));
        item.set("size", static_cast<std::int64_t>(size));
        list.emplace_back(std::move(item));
        sizes.push_back(size);
        position = aligned(position + size);
    }
    collie::Object object = index.toObject("mutt.pack");
    object.set("files", std::move(list));
    MUTT_TRY_ASSIGN(const std::string indexText, collie::write(std::move(object)));

    MUTT_TRY_ASSIGN(const auto writer, files.create(path));
    std::vector<std::byte> header;
    for (const char c : signature) {
        header.push_back(static_cast<std::byte>(c));
    }
    put(header, archiveVersion, 4);
    put(header, 0, 4);
    put(header, position, 8);
    put(header, indexText.size(), 8);
    MUTT_TRY(writer->write(header));

    constexpr std::array<std::byte, alignment> zeros{};
    for (std::size_t i = 0; i < sources.size(); ++i) {
        if (proceed && !proceed(i)) {
            return Error(ErrorCode::Unavailable, "it was cancelled");
        }
        const ArchiveSource& source = sources[i];
        if (source.file.empty()) {
            MUTT_TRY(writer->write(std::as_bytes(std::span(source.text.data(), source.text.size()))));
        } else {
            MUTT_TRY_ASSIGN(const std::vector<std::byte> bytes, files.read(source.file));
            if (bytes.size() != sizes[i]) {
                return Error(ErrorCode::Io, std::format("{} was changed in the meantime", source.file));
            }
            MUTT_TRY(writer->write(bytes));
        }
        MUTT_TRY(writer->write(std::span(zeros).first(static_cast<std::size_t>(aligned(sizes[i]) - sizes[i]))));
    }
    MUTT_TRY(writer->write(std::as_bytes(std::span(indexText.data(), indexText.size()))));
    return writer->finish();
}

}  // namespace mutt::labrador
