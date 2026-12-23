#include "mutt/collie/migrations.h"

#include <format>

#include "mutt/basenji/assert.h"

namespace mutt::collie {

void Migrations::add(std::string format, int fromVersion, Step step) {
    [[maybe_unused]] const bool isNew = steps_.emplace(std::pair(std::move(format), fromVersion), std::move(step)).second;
    MUTT_ASSERT_MSG(isNew, "two migrations convert the same version of a format");
}

Result<void> Migrations::run(Value& file, std::string_view format, int fromVersion, int toVersion) const {
    for (int version = fromVersion; version < toVersion; ++version) {
        const auto step = steps_.find(std::pair(std::string(format), version));
        if (step == steps_.end()) {
            return Error(ErrorCode::UnsupportedVersion,
                         std::format("the file has version {}, which this engine no longer reads. It needs version {}",
                                     fromVersion, toVersion));
        }
        if (auto result = step->second(file); !result) {
            return std::move(result).error().withContext(
                std::format("could not convert the file from version {} to {}", version, version + 1));
        }
        Object* content = file.asObject();
        if (!content) {
            return Error(ErrorCode::InvalidData, "a migration turned the file into something that is not an object");
        }
        content->set("version", version + 1);
    }
    return {};
}

}  // namespace mutt::collie
