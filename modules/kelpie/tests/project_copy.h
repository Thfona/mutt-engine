#pragma once

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <map>
#include <string>
#include <system_error>

#include "mutt/basenji/id.h"
#include "mutt/newfoundland/file_system.h"

namespace mutt::kelpie::test {

// Texts by their names in the project.
using Files = std::map<std::string, std::string>;

// A project in a temporary folder.
struct ProjectCopy {
    newfoundland::FileSystem files;
    std::string folder =
        (std::filesystem::temp_directory_path() / ("mutt-kelpie-" + Id64::random().toString())).generic_string();

    // Of a sample, without what was made by opening it.
    explicit ProjectCopy(const std::string& sample) {
        REQUIRE(files.copy(std::string(MUTT_SAMPLES_FOLDER) + "/" + sample, folder).ok());
        REQUIRE(files.removeAll(folder + "/.mutt-cache").ok());
    }
    explicit ProjectCopy(const Files& content) {
        write("project.mutt", R"({"format": "mutt.project", "version": 1, "name": "Test"})");
        for (const auto& [name, text] : content) {
            write(name, text);
        }
    }
    ~ProjectCopy() {
        std::error_code ignored;
        std::filesystem::remove_all(folder, ignored);
    }
    ProjectCopy(const ProjectCopy&) = delete;
    ProjectCopy& operator=(const ProjectCopy&) = delete;

    void write(const std::string& name, const std::string& text) const {
        const std::string path = folder + "/" + name;
        REQUIRE(files.createFolder(path.substr(0, path.rfind('/'))).ok());
        REQUIRE(files.writeAtomic(path, text).ok());
    }
    // Every file with its content, except for the cache.
    Files content() const {
        Files all;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(folder)) {
            const std::string path = entry.path().generic_string();
            if (entry.is_regular_file() && path.find("/.mutt-cache/") == std::string::npos) {
                all[path.substr(folder.size() + 1)] = files.readText(path).value();
            }
        }
        return all;
    }
};

}  // namespace mutt::kelpie::test
