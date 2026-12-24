#pragma once

#include <cstddef>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "mutt/basenji/result.h"

// An imported asset together with what it was made of, as it is kept in the cache and in exported games.

namespace mutt::labrador {

struct ImportFile {
    std::string importer;
    int version = 0;       // of the loader
    std::string source{};  // hash of the source file. This and the next two are empty in an exported game
    std::string settings{};
    std::map<std::string, std::string> files{};
    std::vector<std::byte> content{};
};

// To notice changes. Not safe against somebody who wants two files to look the same.
std::string contentHash(std::span<const std::byte> bytes);

bool isImportFile(std::span<const std::byte> bytes);
Result<ImportFile> readImportFile(std::span<const std::byte> bytes);
Result<std::vector<std::byte>> writeImportFile(const ImportFile& file);

}  // namespace mutt::labrador
