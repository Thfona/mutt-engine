#include "mutt/shepherd/recovery.h"

#include <algorithm>

#include "mutt/collie/value.h"
#include "mutt/shepherd/document.h"

namespace mutt::shepherd {
namespace {

constexpr const char* fileName = "unsaved.json";
constexpr const char* format = "mutt.recovery";
constexpr int version = 1;

const std::string* text(const collie::Object& object, std::string_view key) {
    const collie::Value* value = object.find(key);
    return value ? value->asString() : nullptr;
}

}  // namespace

RecoveryFile::RecoveryFile(const newfoundland::FileSystem& files, const std::string& projectFolder)
    : files_(files), folder_(newfoundland::joinPath(projectFolder, ".mutt-cache/recovery")) {}

Result<std::optional<RecoveryCopy>> RecoveryFile::read() const {
    const std::string path = newfoundland::joinPath(folder_, fileName);
    if (!files_.isFile(path)) {
        return std::optional<RecoveryCopy>();
    }
    MUTT_TRY_ASSIGN(const std::string content, files_.readText(path));
    MUTT_TRY_ASSIGN(const collie::Object file, collie::parseFile(content, format, version));
    RecoveryCopy copy;
    if (const std::string* scene = text(file, "scene")) {
        copy.scene = *scene;
    }
    const collie::Value* list = file.find("files");
    if (!list || !list->asArray()) {
        return Error(ErrorCode::InvalidData, path + " has no list of files");
    }
    for (const collie::Value& item : *list->asArray()) {
        const collie::Object* entry = item.asObject();
        if (!entry || !text(*entry, "path") || !text(*entry, "text")) {
            return Error(ErrorCode::InvalidData, path + " has an entry without a path or a text");
        }
        const collie::Value* time = entry->find("time");
        copy.files.push_back({*text(*entry, "path"), *text(*entry, "text"),
                              time && time->isNumber() ? static_cast<std::int64_t>(time->number()) : 0});
    }
    return std::optional(std::move(copy));
}

Result<void> RecoveryFile::write(const Document& document, std::int64_t now) {
    std::vector<RecoveryCopy::File> files;
    for (const std::string& path : document.unsavedPaths()) {
        auto content = document.openText(path);
        if (!content) {
            return Error(ErrorCode::InvalidData, (path.empty() ? "the new scene" : path) + " could not be copied");
        }
        const auto before = std::ranges::find(last_, path, &RecoveryCopy::File::path);
        const bool same = before != last_.end() && before->text == *content;
        files.push_back({path, std::move(*content), same ? before->time : now});
    }
    if (files.empty()) {
        return remove();
    }
    if (files == last_) {
        return {};
    }
    collie::Array list;
    for (const RecoveryCopy::File& copy : files) {
        collie::Object entry;
        entry.set("path", copy.path);
        entry.set("time", copy.time);
        entry.set("text", copy.text);
        list.emplace_back(std::move(entry));
    }
    collie::Object file = collie::makeFile(format, version);
    file.set("scene", document.scenePath());
    file.set("files", std::move(list));
    MUTT_TRY_ASSIGN(const std::string content, collie::write(std::move(file)));
    MUTT_TRY(files_.createFolder(folder_));
    MUTT_TRY(files_.writeAtomic(newfoundland::joinPath(folder_, fileName), std::string_view(content)));
    last_ = std::move(files);
    return {};
}

Result<void> RecoveryFile::remove() {
    last_.clear();
    return files_.remove(newfoundland::joinPath(folder_, fileName));
}

Result<std::string> RecoveryFile::setAside() {
    last_.clear();
    for (int number = 1;; ++number) {
        std::string target = newfoundland::joinPath(folder_, "damaged-" + std::to_string(number) + ".json");
        if (!files_.isFile(target)) {
            MUTT_TRY(files_.move(newfoundland::joinPath(folder_, fileName), target));
            return target;
        }
    }
}

}  // namespace mutt::shepherd
