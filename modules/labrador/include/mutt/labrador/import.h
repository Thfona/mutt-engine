#pragma once

#include <cstddef>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "mutt/basenji/result.h"

// The slower step that turns a source file into a form that loads faster. See docs/specs/labrador.md §4.1.

namespace mutt::labrador {

// Passed to AssetLoader::import.
class ImportContext {
public:
    using Read = std::function<Result<std::vector<std::byte>>(const std::string&)>;
    using MakeFolder = std::function<Result<std::string>()>;

    ImportContext(std::string path, Read read, MakeFolder makeFolder)
        : path_(std::move(path)), read_(std::move(read)), makeFolder_(std::move(makeFolder)) {}

    // Of the source file, such as "res://flash.hlsl".
    const std::string& path() const { return path_; }
    // Another file that the result depends on. The asset is imported again when it changes, or when it appears.
    Result<std::vector<std::byte>> read(const std::string& path);

    // An empty folder for files of other programs. It is removed after the import.
    Result<std::string> workFolder();

    // What was read, and the hash of its content. The hash of a file that could not be read is empty.
    const std::map<std::string, std::string>& files() const { return files_; }

private:
    std::string path_;
    Read read_;
    MakeFolder makeFolder_;
    std::string folder_;
    std::map<std::string, std::string> files_;
};

}  // namespace mutt::labrador
