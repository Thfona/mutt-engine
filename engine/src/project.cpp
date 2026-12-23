#include "mutt/engine/project.h"

#include <algorithm>
#include <format>

#include "mutt/labrador/virtual_path.h"

namespace mutt {
namespace {

Result<Project> parseProject(const std::string& text) {
    MUTT_TRY_ASSIGN(const collie::Object file, collie::parseFile(text, "mutt.project", projectVersion));
    Project project;
    const collie::Value* name = file.find("name");
    if (!name || !name->asString() || name->asString()->empty()) {
        return Error(ErrorCode::InvalidData, "\"name\" is missing");
    }
    project.name = *name->asString();
    if (const collie::Value* scene = file.find("startScene")) {
        if (!scene->asString()) {
            return Error(ErrorCode::InvalidData, "\"startScene\" must be a path");
        }
        project.startScene = *scene->asString();
        MUTT_TRY(labrador::parseVirtualPath(project.startScene));
    }
    if (const collie::Value* modules = file.find("modules")) {
        const collie::Array* list = modules->asArray();
        if (!list || !std::ranges::all_of(*list, [](const collie::Value& item) { return item.asString() != nullptr; })) {
            return Error(ErrorCode::InvalidData, "\"modules\" must be a list of names");
        }
        for (const collie::Value& item : *list) {
            project.modules.push_back(*item.asString());
        }
    }
    if (const collie::Value* sections = file.find("sections")) {
        if (!sections->asObject()) {
            return Error(ErrorCode::InvalidData, "\"sections\" must be an object");
        }
        project.sections = *sections->asObject();
    }
    return project;
}

}  // namespace

collie::Value Project::section(std::string_view key) const {
    const collie::Value* found = sections.find(key);
    return found ? *found : collie::Value(collie::Object());
}

Result<Project> loadProject(const newfoundland::FileSystem& files, const std::string& folder) {
    const std::string path = newfoundland::joinPath(folder, "project.mutt");
    if (!files.isFile(path)) {
        return Error(ErrorCode::NotFound, std::format("there is no project.mutt in \"{}\"", folder));
    }
    MUTT_TRY_ASSIGN(const std::string text, files.readText(path));
    auto project = parseProject(text);
    if (!project) {
        return std::move(project).error().withContext("invalid project " + path);
    }
    project->folder = folder;
    return project;
}

}  // namespace mutt
