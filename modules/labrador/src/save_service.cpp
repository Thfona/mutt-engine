#include "mutt/labrador/save_service.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <set>
#include <string_view>

#include "mutt/beagle/log.h"

namespace mutt::labrador {
namespace {

using collie::Array;
using collie::Object;
using collie::Value;
using collie::Var;

constexpr int formatVersion = 1;
constexpr std::string_view extension = ".save";
constexpr std::string_view backupExtension = ".save.bak";
constexpr int maximumDepth = 100;
// The keys of values that JSON does not know. Other keys that begin with $ get a second one.
constexpr std::string_view vectorKey = "$vec2";
constexpr std::string_view rectKey = "$rect";
constexpr std::string_view colorKey = "$color";

bool isUtf8(std::string_view text) {
    for (std::size_t i = 0; i < text.size();) {
        const auto first = static_cast<unsigned char>(text[i]);
        const std::size_t length = first < 0x80 ? 1 : first >= 0xC2 && first < 0xE0 ? 2 : (first & 0xF0) == 0xE0 ? 3
                                   : first >= 0xF0 && first < 0xF5                  ? 4
                                                                                    : 0;
        if (length == 0 || length > text.size() - i) {
            return false;
        }
        for (std::size_t k = 1; k < length; ++k) {
            if ((static_cast<unsigned char>(text[i + k]) & 0xC0) != 0x80) {
                return false;
            }
        }
        // Forms that are longer than needed, halves of a pair, and numbers beyond Unicode.
        const auto second = length > 2 ? static_cast<unsigned char>(text[i + 1]) : 0;
        if ((first == 0xE0 && second < 0xA0) || (first == 0xED && second > 0x9F) || (first == 0xF0 && second < 0x90) ||
            (first == 0xF4 && second > 0x8F)) {
            return false;
        }
        i += length;
    }
    return true;
}

Result<void> checkName(const std::string& name) {
    const bool valid = !name.empty() && std::ranges::all_of(name, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
    });
    if (!valid) {
        return Error(ErrorCode::InvalidArgument,
                     std::format("\"{}\" cannot be the name of a save. Use letters, digits, -, and _", name));
    }
    return {};
}

Value tagged(std::string_view key, std::initializer_list<float> numbers) {
    Object object;
    Array list;
    for (const float number : numbers) {
        list.emplace_back(number);
    }
    object.set(key, std::move(list));
    return object;
}

Error unusable(const std::string& place, std::string_view what) {
    return Error(ErrorCode::InvalidArgument, std::format("{} cannot be saved, because it {}", place, what));
}

Result<Value> toValue(const Var& var, const std::string& place, int depth) {
    if (depth > maximumDepth) {
        return unusable(place, "is nested too deeply");
    }
    if (const auto* flag = var.get<bool>()) {
        return Value(*flag);
    }
    if (const auto* whole = var.get<std::int64_t>()) {
        return Value(*whole);
    }
    if (const auto* number = var.get<double>()) {
        return std::isfinite(*number) ? Result<Value>(Value(*number)) : unusable(place, "is not a finite number");
    }
    if (const auto* text = var.get<std::string>()) {
        return isUtf8(*text) ? Result<Value>(Value(*text)) : unusable(place, "is text that is not valid UTF-8");
    }
    const auto finite = [](std::initializer_list<float> numbers) {
        return std::ranges::all_of(numbers, [](float number) { return std::isfinite(number); });
    };
    if (const auto* vector = var.get<Vec2>()) {
        return finite({vector->x, vector->y}) ? Result<Value>(tagged(vectorKey, {vector->x, vector->y}))
                                              : unusable(place, "contains a number that is not finite");
    }
    if (const auto* rect = var.get<Rect>()) {
        return finite({rect->x, rect->y, rect->width, rect->height})
                   ? Result<Value>(tagged(rectKey, {rect->x, rect->y, rect->width, rect->height}))
                   : unusable(place, "contains a number that is not finite");
    }
    if (const auto* color = var.get<Color>()) {
        return finite({color->r, color->g, color->b, color->a})
                   ? Result<Value>(tagged(colorKey, {color->r, color->g, color->b, color->a}))
                   : unusable(place, "contains a number that is not finite");
    }
    if (const auto* list = var.get<collie::VarList>()) {
        Array array;
        for (std::size_t i = 0; i < list->size(); ++i) {
            MUTT_TRY_ASSIGN(Value item, toValue((*list)[i], std::format("{}[{}]", place, i + 1), depth + 1));
            array.push_back(std::move(item));
        }
        return Value(std::move(array));
    }
    if (const auto* fields = var.get<collie::VarStruct>()) {
        Object object;
        for (const auto& [key, field] : fields->fields) {
            const std::string inner = std::format("{}.{}", place, key);
            if (!isUtf8(key)) {
                return unusable(inner, "has a key that is not valid UTF-8");
            }
            MUTT_TRY_ASSIGN(Value item, toValue(field, inner, depth + 1));
            object.set(key.starts_with('$') ? "$" + key : key, std::move(item));
        }
        return Value(std::move(object));
    }
    return unusable(place, "is not plain data");
}

// The numbers behind one of the special keys. Empty if it is something else.
std::vector<float> numbersOf(const Value& value, std::size_t count) {
    const Array* list = value.asArray();
    std::vector<float> numbers;
    if (list && list->size() == count && std::ranges::all_of(*list, &Value::isNumber)) {
        for (const Value& item : *list) {
            numbers.push_back(static_cast<float>(item.number()));
        }
    }
    return numbers;
}

Var toVar(const Value& value) {
    if (const bool* flag = value.asBool()) {
        return *flag;
    }
    if (const std::int64_t* whole = value.asInt()) {
        return *whole;
    }
    if (value.isNumber()) {
        return value.number();
    }
    if (const std::string* text = value.asString()) {
        return *text;
    }
    if (const Array* array = value.asArray()) {
        collie::VarList list;
        for (const Value& item : *array) {
            list.push_back(toVar(item));
        }
        return list;
    }
    const Object* object = value.asObject();
    if (!object) {
        return {};
    }
    if (object->size() == 1) {
        const auto& [key, item] = *object->begin();
        if (const auto n = numbersOf(item, 2); key == vectorKey && !n.empty()) {
            return Vec2{n[0], n[1]};
        }
        const auto n = numbersOf(item, 4);
        if (key == rectKey && !n.empty()) {
            return Rect{n[0], n[1], n[2], n[3]};
        }
        if (key == colorKey && !n.empty()) {
            return Color{n[0], n[1], n[2], n[3]};
        }
    }
    collie::VarStruct fields;
    for (const auto& [key, item] : *object) {
        fields.fields.emplace_back(key.starts_with("$$") ? key.substr(1) : key, toVar(item));
    }
    return fields;
}

double realTime() {
    return std::floor(std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count());
}

SaveService::Outcome outcomeOf(const Result<void>& result) {
    return result ? SaveService::Outcome(true, std::nullopt) : SaveService::Outcome(false, result.error().text());
}

}  // namespace

SaveService::SaveService(const newfoundland::FileSystem& files, std::string folder, std::int32_t version, Clock clock)
    : files_(files), folder_(std::move(folder)), version_(version), clock_(clock ? std::move(clock) : Clock(realTime)) {}

std::string SaveService::pathOf(const std::string& name) const { return newfoundland::joinPath(folder_, name); }

Result<SaveService::File> SaveService::readFile(const std::string& path) const {
    MUTT_TRY_ASSIGN(const std::string text, files_.readText(path));
    MUTT_TRY_ASSIGN(const Object file, collie::parseFile(text, "mutt.save", formatVersion));
    const Value* version = file.find("saveVersion");
    const Value* time = file.find("time");
    const Value* data = file.find("data");
    if (!version || !version->asInt() || !time || !time->isNumber() || !data || (!data->asObject() && !data->asArray())) {
        return Error(ErrorCode::InvalidData, "a part of the save is missing");
    }
    return File{{toVar(*data)}, {static_cast<std::int32_t>(*version->asInt()), time->number(), false}};
}

Result<SaveService::File> SaveService::find(const std::string& name) const {
    const std::string path = pathOf(name) + std::string(extension);
    const std::string backup = pathOf(name) + std::string(backupExtension);
    const bool exists = files_.isFile(path);
    if (!exists && !files_.isFile(backup)) {
        return Error(ErrorCode::NotFound, std::format("there is no save called \"{}\"", name));
    }
    auto file = exists ? readFile(path) : Result<File>(Error(ErrorCode::NotFound, "the file is missing"));
    if (file) {
        return file;
    }
    auto before = readFile(backup);
    if (!before) {
        return std::move(file).error().withContext(std::format("the save \"{}\" and its backup cannot be read", name));
    }
    before->info.recovered = true;
    return before;
}

Result<SaveService::Outcome> SaveService::write(const std::string& name, const collie::PlainData& data) const {
    MUTT_TRY(checkName(name));
    if (!data.value.get<collie::VarStruct>() && !data.value.get<collie::VarList>()) {
        return Error(ErrorCode::InvalidArgument, "only a table can be saved");
    }
    Object file = collie::makeFile("mutt.save", formatVersion);
    file.set("saveVersion", static_cast<int>(version_));
    file.set("time", static_cast<std::int64_t>(clock_()));
    MUTT_TRY_ASSIGN(Value content, toValue(data.value, "data", 0));
    file.set("data", std::move(content));
    MUTT_TRY_ASSIGN(const std::string text, collie::write(file));

    const std::string path = pathOf(name) + std::string(extension);
    const auto store = [&]() -> Result<void> {
        MUTT_TRY(files_.createFolder(folder_));
        // A damaged file must not replace a good backup.
        const auto now = files_.stamp(path);
        const auto known = written_.find(path);
        const bool isKnown = now && known != written_.end() && known->second == *now;
        if (isKnown || (now && readFile(path).ok())) {
            MUTT_TRY_ASSIGN(const std::string before, files_.readText(path));
            MUTT_TRY(files_.writeAtomic(pathOf(name) + std::string(backupExtension), std::string_view(before)));
        }
        written_.erase(path);
        MUTT_TRY(files_.writeAtomic(path, std::string_view(text)));
        if (const auto stamp = files_.stamp(path)) {
            written_.insert_or_assign(path, *stamp);
        }
        return {};
    };
    const auto result = store();
    if (!result) {
        MUTT_LOG_ERROR("save", "\"{}\" could not be saved: {}", name, result.error().text());
    }
    return outcomeOf(result);
}

Result<std::tuple<std::optional<collie::PlainData>, std::optional<SaveInfo>>> SaveService::read(
    const std::string& name) const {
    using Found = std::tuple<std::optional<collie::PlainData>, std::optional<SaveInfo>>;
    MUTT_TRY(checkName(name));
    auto file = find(name);
    if (!file) {
        if (file.error().code() != ErrorCode::NotFound) {
            MUTT_LOG_ERROR("save", "{}", file.error().text());
        }
        return Found();
    }
    if (file->info.recovered) {
        MUTT_LOG_WARN("save", "the save \"{}\" is damaged, so the one before it is used", name);
    }
    return Found(std::move(file->data), file->info);
}

std::vector<SaveEntry> SaveService::list() const {
    std::set<std::string> names;
    // Without a folder, nothing has been saved yet.
    if (const auto entries = files_.list(folder_)) {
        for (const newfoundland::FolderEntry& entry : *entries) {
            for (const std::string_view ending : {backupExtension, extension}) {
                if (!entry.isFolder && entry.name.ends_with(ending)) {
                    names.insert(entry.name.substr(0, entry.name.size() - ending.size()));
                }
            }
        }
    }
    std::vector<SaveEntry> saves;
    for (const std::string& name : names) {
        if (!checkName(name)) {
            continue;
        }
        if (const auto file = find(name)) {
            saves.push_back({name, file->info.version, file->info.time});
        }
    }
    std::ranges::stable_sort(saves, std::ranges::greater{}, &SaveEntry::time);
    return saves;
}

Result<SaveService::Outcome> SaveService::remove(const std::string& name) const {
    MUTT_TRY(checkName(name));
    // The backup goes first, so that it cannot bring the save back if this is interrupted.
    auto result = files_.remove(pathOf(name) + std::string(backupExtension));
    if (result) {
        result = files_.remove(pathOf(name) + std::string(extension));
    }
    return outcomeOf(result);
}

void registerSaveTypes(collie::TypeRegistry& registry) {
    using collie::Attr;
    registry.struct_<SaveInfo>("SaveInfo")
        .description("What is known about a save besides its data.")
        .property("version", &SaveInfo::version, Attr::tooltip("The saveVersion of the project when it was written"))
        .property("time", &SaveInfo::time, Attr::tooltip("When it was written, in seconds since 1970, as in os.time"))
        .property("recovered", &SaveInfo::recovered,
                  Attr::tooltip("Whether the save was damaged, and this is the one before it"));
    registry.struct_<SaveEntry>("SaveEntry")
        .description("One of the saves that Save.list returns.")
        .property("name", &SaveEntry::name, Attr::tooltip("The name that it was written with"))
        .property("version", &SaveEntry::version, Attr::tooltip("The saveVersion of the project when it was written"))
        .property("time", &SaveEntry::time, Attr::tooltip("When it was written, in seconds since 1970, as in os.time"));
    registry.service<SaveService>("Save")
        .description("What the player keeps between two runs of the game.")
        .method("write", &SaveService::write, {"name", "data"},
                "Saves a table. Returns true, or false and the reason. A table with something that cannot be saved is an "
                "error.")
        .method("read", &SaveService::read, {"name"},
                "The table and what is known about the save, or nil if there is no such save.")
        .method("list", &SaveService::list, {}, "All saves, the newest first.")
        .method("delete", &SaveService::remove, {"name"},
                "Removes a save and its backup. Returns true, or false and the reason.");
}

}  // namespace mutt::labrador
