#include "mutt/collie/migrations.h"

#include <format>

namespace mutt::collie {

void Migrations::add(std::string format, int fromVersion, Step step) {
    steps_[std::pair(std::move(format), fromVersion)].push_back(std::move(step));
}

Result<void> Migrations::run(Value& file, std::string_view format, int fromVersion, int toVersion) const {
    for (int version = fromVersion; version < toVersion; ++version) {
        const auto steps = steps_.find(std::pair(std::string(format), version));
        if (steps == steps_.end()) {
            return Error(ErrorCode::UnsupportedVersion,
                         std::format("the file has version {}, which this engine no longer reads. It needs version {}",
                                     fromVersion, toVersion));
        }
        for (const Step& step : steps->second) {
            if (auto result = step(file); !result) {
                return std::move(result).error().withContext(
                    std::format("could not convert the file from version {} to {}", version, version + 1));
            }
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
