#include <algorithm>
#include <format>

#include "mutt/beagle/log.h"
#include "mutt/bernard/export.h"
#include "mutt/labrador/virtual_path.h"

namespace mutt::bernard {
namespace {

Error wrong(std::string_view key, std::string_view needed) {
    return Error(ErrorCode::InvalidData, std::format("export: \"{}\" must be {}", key, needed));
}

Result<void> readText(const collie::Object& section, std::string_view key, std::string& text) {
    if (const collie::Value* value = section.find(key)) {
        if (!value->asString()) {
            return wrong(key, "text");
        }
        text = *value->asString();
    }
    return {};
}

}  // namespace

Result<ExportSettings> readExportSettings(const collie::Value& section) {
    const collie::Object* object = section.asObject();
    if (!object) {
        return Error(ErrorCode::InvalidData, "export: the section must be an object");
    }
    constexpr std::string_view known[] = {"version", "icon", "copyright", "include", "alwaysInclude", "archive"};
    for (const auto& entry : *object) {
        if (std::ranges::find(known, entry.first) == std::end(known)) {
            MUTT_LOG_WARN("bernard", "export: unknown entry \"{}\" is ignored", entry.first);
        }
    }
    ExportSettings settings;
    MUTT_TRY(readText(*object, "version", settings.version));
    if (settings.version.empty() || settings.version.front() < '0' || settings.version.front() > '9') {
        return wrong("version", "a version such as \"1.0.0\"");
    }
    MUTT_TRY(readText(*object, "icon", settings.icon));
    if (!settings.icon.empty()) {
        MUTT_TRY_ASSIGN(const labrador::VirtualPath path, labrador::parseVirtualPath(settings.icon));
        if (path.root != labrador::Root::Res) {
            return wrong("icon", "a file of the project, such as \"res://icon.png\"");
        }
    }
    MUTT_TRY(readText(*object, "copyright", settings.copyright));
    std::string include = "used";
    MUTT_TRY(readText(*object, "include", include));
    if (include != "used" && include != "all") {
        return wrong("include", "\"used\" or \"all\"");
    }
    settings.includeAll = include == "all";
    if (const collie::Value* list = object->find("alwaysInclude")) {
        const collie::Array* paths = list->asArray();
        const auto isPath = [](const collie::Value& path) {
            return path.asString() && path.asString()->starts_with("res://");
        };
        if (!paths || !std::ranges::all_of(*paths, isPath)) {
            return wrong("alwaysInclude", "a list of paths, such as [\"res://levels/\"]");
        }
        for (const collie::Value& path : *paths) {
            settings.alwaysInclude.push_back(*path.asString());
        }
    }
    if (const collie::Value* archive = object->find("archive")) {
        if (!archive->asBool()) {
            return wrong("archive", "true or false");
        }
        settings.archive = *archive->asBool();
    }
    return settings;
}

}  // namespace mutt::bernard
