#include "mutt/engine/project.h"

#include <algorithm>
#include <format>
#include <limits>

#include "mutt/beagle/log.h"
#include "mutt/labrador/virtual_path.h"

namespace mutt {

Result<Project> parseProject(const std::string& text) {
    MUTT_TRY_ASSIGN(const collie::Object file, collie::parseFile(text, "mutt.project", projectVersion));
    constexpr std::string_view known[] = {"format",     "version", "name",    "identifier", "saveVersion",
                                          "startScene", "modules", "sections"};
    for (const auto& entry : file) {
        if (std::ranges::find(known, entry.first) == std::end(known)) {
            MUTT_LOG_WARN("engine", "project.mutt: unknown entry \"{}\" is ignored", entry.first);
        }
    }
    Project project;
    const collie::Value* name = file.find("name");
    if (!name || !name->asString() || name->asString()->empty()) {
        return Error(ErrorCode::InvalidData, "\"name\" is missing");
    }
    project.name = *name->asString();
    if (const collie::Value* identifier = file.find("identifier")) {
        const std::string* given = identifier->asString();
        const auto isAllowed = [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-' ||
                   c == '_';
        };
        if (!given || given->empty() || given->front() == '.' || given->back() == '.' ||
            !std::ranges::all_of(*given, isAllowed)) {
            return Error(ErrorCode::InvalidData, "\"identifier\" must consist of letters, digits, dots, - and _, such as "
                                                 "com.example.goodboy");
        }
        project.identifier = *given;
    }
    if (const collie::Value* version = file.find("saveVersion")) {
        if (!version->asInt() || *version->asInt() < 1 || *version->asInt() > std::numeric_limits<int>::max()) {
            return Error(ErrorCode::InvalidData, "\"saveVersion\" must be a whole number from 1");
        }
        project.saveVersion = static_cast<int>(*version->asInt());
    }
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

collie::Value Project::section(std::string_view key) const {
    const collie::Value* found = sections.find(key);
    return found ? *found : collie::Value(collie::Object());
}

std::string Project::dataFolderName() const {
    if (!identifier.empty()) {
        return identifier;
    }
    // What Windows does not allow in the name of a folder.
    std::string folderName = name;
    for (char& c : folderName) {
        if (static_cast<unsigned char>(c) < 0x20 || std::string_view("<>:\"/\\|?*").find(c) != std::string_view::npos) {
            c = '_';
        }
    }
    while (!folderName.empty() && (folderName.back() == '.' || folderName.back() == ' ')) {
        folderName.pop_back();
    }
    return folderName.empty() ? "Game" : folderName;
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

Result<Project> loadPackedProject(const newfoundland::FileSystem& files, const std::string& archive) {
    MUTT_TRY_ASSIGN(labrador::Archive opened, labrador::Archive::open(files, archive));
    auto project = [&]() -> Result<Project> {
        MUTT_TRY_ASSIGN(const std::string text, opened.readText("project.mutt"));
        return parseProject(text);
    }();
    if (!project) {
        return std::move(project).error().withContext("invalid project in " + archive);
    }
    project->archive = std::make_shared<const labrador::Archive>(std::move(opened));
    return project;
}

}  // namespace mutt
