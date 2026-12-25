#include <algorithm>
#include <deque>
#include <format>
#include <map>
#include <set>

#include "mutt/bernard/export.h"
#include "mutt/collie/serialize.h"
#include "mutt/labrador/virtual_path.h"

namespace mutt::bernard {
namespace {

using collie::Object;
using collie::Value;
using labrador::AssetEntry;

constexpr std::string_view resPrefix = "res://";
constexpr std::string_view scriptType = "Script";
constexpr std::size_t shownProblems = 10;

// Every text in the data, such as the names of scenes in the properties of a script.
void findTexts(const Value& value, const std::function<void(const std::string&)>& found) {
    if (const std::string* text = value.asString()) {
        found(*text);
    } else if (const collie::Array* array = value.asArray()) {
        for (const Value& item : *array) {
            findTexts(item, found);
        }
    } else if (const Object* object = value.asObject()) {
        for (const auto& [name, item] : *object) {
            findTexts(item, found);
        }
    }
}

// Complete strings in a script that start with res://.
void findPaths(std::string_view script, const std::function<void(std::string_view)>& found) {
    for (std::size_t at = script.find(resPrefix); at != std::string_view::npos; at = script.find(resPrefix, at + 1)) {
        if (at == 0) {
            continue;
        }
        const char quote = script[at - 1];
        // Other quotes and brackets can be a part of the name.
        const std::string_view end = quote == '"' ? "\"" : quote == '\'' ? "'" : quote == '[' ? "]]" : "";
        const std::size_t stop = end.empty() ? std::string_view::npos : script.find(end, at);
        if (stop != std::string_view::npos && stop < script.find('\n', at)) {
            found(script.substr(at, stop - at));
        }
    }
}

class Planner {
public:
    explicit Planner(const labrador::AssetManager& assets) : assets_(assets) {}

    Result<ExportPlan> make() {
        ExportPlan plan;
        plan.projectFolder = assets_.folders().project;
        const std::string path = newfoundland::joinPath(plan.projectFolder, "project.mutt");
        MUTT_TRY_ASSIGN(const std::string text, assets_.files().readText(path));
        MUTT_TRY_ASSIGN(const Value parsed, collie::parse(text));
        if (!parsed.asObject()) {
            return Error(ErrorCode::InvalidData, "project.mutt is not a project");
        }
        Object project = *parsed.asObject();
        const Value* name = project.find("name");
        if (!name || !name->asString() || name->asString()->empty()) {
            return Error(ErrorCode::InvalidData, "the project has no name");
        }
        plan.name = *name->asString();
        const Value* identifier = project.find("identifier");
        if (!identifier || !identifier->asString() || identifier->asString()->empty()) {
            plan.warnings.push_back(
                "The project has no identifier, so saves are kept under its name, and are lost when the name changes. "
                "Choose an identifier in the project settings before you publish the game");
        }
        if (Value* sections = project.find("sections"); sections && sections->asObject()) {
            if (const Value* section = sections->asObject()->find("export")) {
                MUTT_TRY_ASSIGN(plan.settings, readExportSettings(*section));
                // Players do not need it.
                sections->asObject()->erase("export");
            }
        }
        const Value* scene = project.find("startScene");
        if (!scene || !scene->asString() || scene->asString()->empty()) {
            return Error(ErrorCode::InvalidData, "the project has no start scene, so the game could not start");
        }
        need({{}, *scene->asString()}, "The project");

        addData(project, "The project");
        for (const auto& [assetPath, entry] : assets_.index().entries()) {
            // Scripts are small, and often loaded by name.
            if (plan.settings.includeAll || assets_.typeOf(assetPath) == scriptType) {
                addAsset(entry);
            }
        }
        addAlways(plan.settings);
        if (!plan.settings.icon.empty() &&
            !assets_.files().isFile(newfoundland::joinPath(plan.projectFolder, withoutPrefix(plan.settings.icon)))) {
            problem(std::format("The icon {} does not exist", plan.settings.icon));
        }
        while (!waiting_.empty()) {
            const AssetEntry* entry = waiting_.front();
            waiting_.pop_front();
            MUTT_TRY(follow(*entry));
        }
        for (const std::string& assetPath : added_) {
            auto content = assets_.importForGame(assetPath);
            if (!content) {
                problem(std::format("{} cannot be imported: {}", assetPath, content.error().text()));
            } else if (*content) {
                plan.imported.emplace(withoutPrefix(assetPath),
                                      std::string(reinterpret_cast<const char*>((*content)->data()), (*content)->size()));
            }
        }
        if (!problems_.empty()) {
            return failure();
        }

        MUTT_TRY_ASSIGN(plan.projectText, collie::write(Value(std::move(project))));
        plan.files.assign(files_.begin(), files_.end());
        std::vector<AssetEntry> entries;
        for (const auto& [assetPath, entry] : assets_.index().entries()) {
            if (added_.contains(assetPath)) {
                entries.push_back(entry);
            } else if (assets_.belongsInGames(assetPath)) {
                plan.leftOut.push_back(assetPath);
            }
        }
        plan.index = labrador::AssetIndex::of(std::move(entries));
        return plan;
    }

private:
    static std::string withoutPrefix(std::string_view path) { return std::string(path.substr(resPrefix.size())); }

    void problem(std::string text) {
        if (std::ranges::find(problems_, text) == problems_.end()) {
            problems_.push_back(std::move(text));
        }
    }

    Error failure() const {
        std::string text = problems_.front();
        for (std::size_t i = 1; i < std::min(problems_.size(), shownProblems); ++i) {
            text += "\n" + problems_[i];
        }
        if (problems_.size() > shownProblems) {
            text += std::format("\nand {} more", problems_.size() - shownProblems);
        }
        return Error(ErrorCode::NotFound, std::move(text));
    }

    void addAsset(const AssetEntry& entry) {
        if (assets_.belongsInGames(entry.path) && added_.insert(entry.path).second) {
            files_.insert(withoutPrefix(entry.path));
            waiting_.push_back(&entry);
        }
    }

    // Something that the game cannot do without.
    void need(const collie::AssetReference& reference, const std::string& user) {
        const labrador::AssetIndex& index = assets_.index();
        const AssetEntry* entry = reference.id ? index.find(reference.id) : nullptr;
        if (!entry) {
            entry = index.find(reference.path);
        }
        if (entry) {
            if (assets_.typeOf(entry->path).empty()) {
                problem(std::format("{} refers to {}, but nothing can load it", user, entry->path));
            }
            addAsset(*entry);
            return;
        }
        if (!reference.path.empty() && !reference.path.starts_with(resPrefix)) {
            return;  // a part of the engine
        }
        const std::string name = reference.path.empty() ? reference.id.toString() : reference.path;
        const bool exists = !reference.path.empty() && assets_.listing().files.contains(withoutPrefix(reference.path));
        problem(std::format("{} refers to {}, {}", user, name, exists ? "but it is no asset" : "which does not exist"));
    }

    // Texts can be anything, so one that names no asset is no mistake.
    void addText(std::string_view text) {
        if (text.starts_with(resPrefix)) {
            if (const AssetEntry* entry = assets_.index().find(text)) {
                addAsset(*entry);
            }
        }
    }

    void addData(const Object& data, const std::string& user) {
        for (const collie::AssetReference& reference : collie::findAssetReferences(data)) {
            need(reference, user);
        }
        for (const auto& [name, value] : data) {
            findTexts(value, [&](const std::string& text) { addText(text); });
        }
    }

    Result<void> follow(const AssetEntry& entry) {
        addData(entry.settings, entry.path);
        const std::string file = newfoundland::joinPath(assets_.folders().project, withoutPrefix(entry.path));
        const auto stamp = assets_.files().stamp(file);
        if (!stamp) {
            problem(std::format("{} does not exist any more", entry.path));
            return {};
        }
        const bool isScript = assets_.typeOf(entry.path) == scriptType;
        // Images and sounds refer to nothing, and can be large.
        const std::uint64_t probe = std::min<std::uint64_t>(stamp->size, 64);
        MUTT_TRY_ASSIGN(const std::vector<std::byte> start, assets_.files().readPart(file, 0, probe));
        const std::string_view beginning(reinterpret_cast<const char*>(start.data()), start.size());
        const std::size_t first = beginning.find_first_not_of(" \t\r\n");
        if (!isScript && (first == std::string_view::npos || beginning[first] != '{')) {
            return {};
        }
        MUTT_TRY_ASSIGN(const std::string text, assets_.files().readText(file));
        if (isScript) {
            findPaths(text, [&](std::string_view path) { addText(path); });
            return {};
        }
        const auto data = collie::parse(text);
        if (!data) {
            problem(std::format("{} cannot be read: {}", entry.path, data.error().text()));
        } else if (data->asObject()) {
            addData(*data->asObject(), entry.path);
        }
        return {};
    }

    void addAlways(const ExportSettings& settings) {
        for (const std::string& path : settings.alwaysInclude) {
            const std::string wanted = withoutPrefix(path);
            const bool isFolder = wanted.empty() || wanted.ends_with('/') || assets_.listing().folders.contains(wanted);
            const std::string prefix = isFolder && !wanted.empty() && !wanted.ends_with('/') ? wanted + "/" : wanted;
            bool found = false;
            for (const auto& [file, stamp] : assets_.listing().files) {
                if (file.ends_with(".meta") || file == "project.mutt" ||
                    !(isFolder ? file.starts_with(prefix) : file == wanted)) {
                    continue;
                }
                found = true;
                if (const AssetEntry* entry = assets_.index().find(std::string(resPrefix) + file)) {
                    addAsset(*entry);
                } else {
                    files_.insert(file);
                }
            }
            if (!found) {
                problem(std::format("{} should always be included, but it does not exist or is empty", path));
            }
        }
    }

    const labrador::AssetManager& assets_;
    std::set<std::string> added_;  // paths of assets
    std::set<std::string> files_;  // relative
    std::deque<const AssetEntry*> waiting_;
    std::vector<std::string> problems_;
};

}  // namespace

Result<ExportPlan> planExport(const labrador::AssetManager& assets) { return Planner(assets).make(); }

}  // namespace mutt::bernard
