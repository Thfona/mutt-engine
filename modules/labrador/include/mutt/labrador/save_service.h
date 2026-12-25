#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

#include "mutt/collie/registry.h"
#include "mutt/newfoundland/file_system.h"

namespace mutt::labrador {

// What is known about a save besides its data.
struct SaveInfo {
    std::int32_t version = 1;  // saveVersion of the project when it was written
    double time = 0.0;         // seconds since 1970
    bool recovered = false;    // the data is that of the save before, because this one is damaged
};

struct SaveEntry {
    std::string name;
    std::int32_t version = 1;
    double time = 0.0;
};

// What the player keeps between two runs of the game. Scripts know it as Save. See docs/specs/labrador.md §4.4.
class SaveService final : public collie::Reflected {
public:
    using Clock = std::function<double()>;
    // Whether it worked, and otherwise the reason.
    using Outcome = std::tuple<bool, std::optional<std::string>>;

    // The version is the game's own. The clock gives seconds since 1970, and is the real one if it is empty.
    SaveService(const newfoundland::FileSystem& files, std::string folder, std::int32_t version, Clock clock = {});

    // The save before becomes the backup. An error if the name or the data cannot be used.
    Result<Outcome> write(const std::string& name, const collie::PlainData& data) const;
    // Empty if there is no such save, or if neither it nor its backup can be read.
    Result<std::tuple<std::optional<collie::PlainData>, std::optional<SaveInfo>>> read(const std::string& name) const;
    // Newest first. Those that cannot be read are missing.
    std::vector<SaveEntry> list() const;
    // Also removes the backup. It is not a failure if there is no such save.
    Result<Outcome> remove(const std::string& name) const;

private:
    struct File {
        collie::PlainData data;
        SaveInfo info;
    };
    std::string pathOf(const std::string& name) const;
    Result<File> readFile(const std::string& path) const;
    // The save, or its backup. NotFound if there is neither.
    Result<File> find(const std::string& name) const;

    const newfoundland::FileSystem& files_;
    std::string folder_;
    std::int32_t version_;
    Clock clock_;
    // The files that this service wrote. They are not damaged as long as they look the same.
    mutable std::map<std::string, newfoundland::FileStamp> written_;
};

void registerSaveTypes(collie::TypeRegistry& registry);

}  // namespace mutt::labrador
