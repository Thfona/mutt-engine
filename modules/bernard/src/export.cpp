#include "mutt/bernard/export.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <format>
#include <optional>
#include <set>
#include <thread>

#include "default_icon.h"
#include "mutt/basenji/id.h"
#include "mutt/beagle/log.h"
#include "mutt/labrador/archive.h"
#include "mutt/labrador/virtual_path.h"
#include "mutt/newfoundland/icon.h"
#include "mutt/newfoundland/process.h"
#include "notices.h"
#include "program_file.h"

namespace mutt::bernard {
namespace {

using newfoundland::FileSystem;
using newfoundland::joinPath;

constexpr int smallestIcon = 512;
#ifdef _WIN32
constexpr bool isWindows = true;
constexpr std::array iconSizes{16, 24, 32, 48, 64, 128, 256};
#else
constexpr bool isWindows = false;
constexpr std::array iconSizes{512};
#endif

// Says that a folder was made by an export, and what belongs to it.
constexpr std::string_view markerName = ".mutt-export";

std::string withoutTrailingSlash(std::string path) {
    std::ranges::replace(path, '\\', '/');
    while (path.size() > 1 && path.back() == '/') {
        path.pop_back();
    }
    return path;
}

Result<void> listFiles(const FileSystem& files, const std::string& folder, const std::string& inside,
                       std::vector<std::string>& result) {
    MUTT_TRY_ASSIGN(const auto entries, files.list(inside.empty() ? folder : joinPath(folder, inside)));
    for (const newfoundland::FolderEntry& entry : entries) {
        const std::string name = inside.empty() ? entry.name : inside + "/" + entry.name;
        if (entry.isFolder) {
            MUTT_TRY(listFiles(files, folder, name, result));
        } else if (name != markerName) {
            result.push_back(name);
        }
    }
    return {};
}

// An error if the folder contains anything that an export did not write.
Result<void> checkTarget(const FileSystem& files, const std::string& folder) {
    if (files.isFile(folder)) {
        return Error(ErrorCode::AlreadyExists, std::format("{} is a file", folder));
    }
    if (!files.isFolder(folder)) {
        return {};
    }
    std::vector<std::string> present;
    MUTT_TRY(listFiles(files, folder, "", present));
    const std::string marker = joinPath(folder, markerName);
    if (!files.isFile(marker)) {
        if (present.empty()) {
            return {};
        }
        return Error(ErrorCode::AlreadyExists,
                     std::format("{} contains files and was not made by an export. Choose an empty folder", folder));
    }
    MUTT_TRY_ASSIGN(const std::string text, files.readText(marker));
    MUTT_TRY_ASSIGN(const collie::Object object, collie::parseFile(text, "mutt.export", 1));
    std::set<std::string> known;
    if (const collie::Value* list = object.find("files"); list && list->asArray()) {
        for (const collie::Value& file : *list->asArray()) {
            if (file.asString()) {
                known.insert(*file.asString());
            }
        }
    }
    const auto other = std::ranges::find_if(present, [&](const std::string& file) { return !known.contains(file); });
    if (other != present.end()) {
        return Error(ErrorCode::AlreadyExists,
                     std::format("{} contains \"{}\", which no export has written. Move it, so that it is not lost",
                                 folder, *other));
    }
    return {};
}

std::span<const std::byte> bytesOf(std::span<const unsigned char> data) { return std::as_bytes(data); }

class Exporter {
public:
    Exporter(const FileSystem& files, const ExportPlan& plan, const ExportOptions& options)
        : files_(files), plan_(plan), options_(options), target_(withoutTrailingSlash(options.folder)) {}
    Exporter(const Exporter&) = delete;
    Exporter& operator=(const Exporter&) = delete;
    ~Exporter() {
        if (!work_.empty()) {
            if (const auto removed = files_.removeAll(work_); !removed) {
                MUTT_LOG_WARN("bernard", "a folder of the export is left: {}", removed.error().text());
            }
        }
    }

    Result<ExportResult> run() {
        if (target_.empty()) {
            return Error(ErrorCode::InvalidArgument, "no folder was given for the game");
        }
        const std::string project = withoutTrailingSlash(plan_.projectFolder);
        if (target_ == project || project.starts_with(target_ + "/") || target_.starts_with(project + "/")) {
            return Error(ErrorCode::InvalidArgument,
                         "the game cannot be in the folder of the project, or the other way around");
        }
        if (!files_.isFile(options_.program)) {
            return Error(ErrorCode::NotFound, std::format("there is no program at {}", options_.program));
        }
        MUTT_TRY(checkTarget(files_, target_));

        // Next to the target, so that it is on the same disk and can be moved.
        const std::string work = target_ + "." + Id64::random().toString() + ".tmp";
        MUTT_TRY(files_.createFolder(work));
        work_ = work;
        program_ = programFileName(plan_.name);
        MUTT_TRY(report(0.0f, "Copying the program"));
        MUTT_TRY(copyProgram());
        MUTT_TRY(report(0.1f, "Writing the assets"));
        MUTT_TRY(plan_.settings.archive ? writePack() : writeLoose());
        MUTT_TRY(report(0.8f, "Adding licenses"));
        MUTT_TRY(writeLicenses());
        MUTT_TRY(report(0.85f, "Testing the game"));
        MUTT_TRY(test());
        MUTT_TRY_ASSIGN(const std::uint64_t bytes, writeMarker());
        // The last moment to stop.
        MUTT_TRY(report(0.95f, "Replacing the earlier export"));
        MUTT_TRY(replace());
        if (options_.progress) {
            options_.progress(1.0f, "Done");
        }
        return ExportResult{joinPath(target_, program_), bytes};
    }

private:
    Result<void> report(float done, std::string_view step) const {
        if (options_.progress && !options_.progress(done, step)) {
            return Error(ErrorCode::Unavailable, "the export was cancelled");
        }
        return {};
    }
    Result<void> reportFile(std::size_t file) const {
        return report(0.1f + 0.7f * static_cast<float>(file) / static_cast<float>(plan_.files.size() + 1),
                      "Writing the assets");
    }
    std::string source(const std::string& file) const { return joinPath(plan_.projectFolder, file); }

    Result<std::vector<std::byte>> readIcon() const {
        if (plan_.settings.icon.empty()) {
            const auto icon = bytesOf(resources::default_icon);
            return std::vector<std::byte>(icon.begin(), icon.end());
        }
        MUTT_TRY_ASSIGN(std::vector<std::byte> icon,
                        files_.read(source(plan_.settings.icon.substr(std::string_view("res://").size()))));
        const auto size = newfoundland::iconSize(icon);
        if (!size) {
            Error error = size.error();
            return std::move(error).withContext("the icon " + plan_.settings.icon);
        }
        if (*size < smallestIcon) {
            return Error(ErrorCode::InvalidData, std::format("the icon {} is {} pixels wide, but needs at least {}",
                                                             plan_.settings.icon, *size, smallestIcon));
        }
        return icon;
    }

    Result<void> copyProgram() const {
        const std::string program = joinPath(work_, program_);
        MUTT_TRY(files_.copy(options_.program, program));
        MUTT_TRY(files_.makeExecutable(program));
        MUTT_TRY_ASSIGN(const std::vector<std::byte> icon, readIcon());
        ProgramDetails details{.name = plan_.name,
                               .version = plan_.settings.version,
                               .copyright = plan_.settings.copyright,
                               .fileName = program_,
                               .icons = {}};
        for (const int size : iconSizes) {
            MUTT_TRY_ASSIGN(std::vector<std::byte> scaled, newfoundland::scaleIcon(icon, size));
            details.icons.push_back({size, std::move(scaled)});
        }
        if (isWindows) {
            return setProgramDetails(program, details);
        }
        // Programs have no icon on Linux, so it is a file that a desktop entry or a store can use.
        return files_.writeAtomic(program + ".png", details.icons.front().png);
    }

    Result<void> writePack() const {
        std::vector<labrador::ArchiveSource> sources{{"project.mutt", "", plan_.projectText}};
        for (const std::string& file : plan_.files) {
            const auto imported = plan_.imported.find(file);
            sources.push_back(imported != plan_.imported.end()
                                  ? labrador::ArchiveSource{file, "", imported->second}
                                  : labrador::ArchiveSource{file, source(file)});
        }
        return labrador::writeArchive(files_, joinPath(work_, labrador::Archive::fileName), sources, plan_.index,
                                      [this](std::size_t file) { return reportFile(file).ok(); });
    }

    Result<void> writeLoose() const {
        MUTT_TRY(files_.writeAtomic(joinPath(work_, "project.mutt"), plan_.projectText));
        for (std::size_t i = 0; i < plan_.files.size(); ++i) {
            MUTT_TRY(reportFile(i));
            const std::string path = joinPath(work_, plan_.files[i]);
            MUTT_TRY(files_.createFolder(path.substr(0, path.rfind('/'))));
            const auto imported = plan_.imported.find(plan_.files[i]);
            MUTT_TRY(imported != plan_.imported.end() ? files_.writeAtomic(path, std::string_view(imported->second))
                                                      : files_.copy(source(plan_.files[i]), path));
        }
        return plan_.index.save(files_, work_);
    }

    Result<void> writeLicenses() const {
        const std::string folder = joinPath(work_, "licenses");
        // First the project's own, because they need a folder that does not exist.
        if (files_.isFolder(source("licenses"))) {
            std::vector<std::string> own;
            MUTT_TRY(listFiles(files_, source("licenses"), "", own));
            for (const std::string& file : own) {
                if (file.ends_with(".meta")) {
                    continue;
                }
                const std::string path = joinPath(folder, file);
                MUTT_TRY(files_.createFolder(path.substr(0, path.rfind('/'))));
                // With loose files, it can be there already.
                if (!files_.isFile(path)) {
                    MUTT_TRY(files_.copy(joinPath(source("licenses"), file), path));
                }
            }
        }
        MUTT_TRY(files_.createFolder(folder));
        return files_.writeAtomic(joinPath(folder, "THIRD_PARTY_NOTICES.txt"), bytesOf(resources::notices));
    }

    Result<void> test() const {
        MUTT_TRY_ASSIGN(const newfoundland::ProgramResult result,
                        newfoundland::runProgram({joinPath(work_, program_), "--check"}));
        if (result.exitCode != 0) {
            return Error(ErrorCode::InvalidData, std::format("the exported game does not work (exit code {}):\n{}",
                                                             result.exitCode, result.output));
        }
        return {};
    }

    Result<std::uint64_t> writeMarker() const {
        std::vector<std::string> written;
        MUTT_TRY(listFiles(files_, work_, "", written));
        std::uint64_t bytes = 0;
        collie::Array list;
        for (std::string& file : written) {
            const auto stamp = files_.stamp(joinPath(work_, file));
            bytes += stamp ? stamp->size : 0;
            list.emplace_back(std::move(file));
        }
        collie::Object marker = collie::makeFile("mutt.export", 1);
        marker.set("files", std::move(list));
        MUTT_TRY_ASSIGN(const std::string text, collie::write(std::move(marker)));
        MUTT_TRY(files_.writeAtomic(joinPath(work_, markerName), text));
        return bytes;
    }

    // Windows cannot move a folder while a program has a file in it open. A virus scanner does that for a moment,
    // most of all with a new program.
    Result<void> moveSoon(const std::string& from, const std::string& to) const {
        constexpr int attempts = 20;
        for (int attempt = 1;; ++attempt) {
            auto moved = files_.move(from, to);
            if (moved || !isWindows || moved.error().code() != ErrorCode::Io || attempt == attempts) {
                return moved;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }

    Result<void> replace() {
        // The folder could have changed while this was working.
        MUTT_TRY(checkTarget(files_, target_));
        std::string old;
        if (files_.isFolder(target_)) {
            old = target_ + "." + Id64::random().toString() + ".old";
            if (auto moved = moveSoon(target_, old); !moved) {
                return std::move(moved).error().withContext(
                    "the earlier export cannot be replaced. Is the game still running?");
            }
        }
        if (auto moved = moveSoon(work_, target_); !moved) {
            if (!old.empty()) {
                if (const auto back = moveSoon(old, target_); !back) {
                    MUTT_LOG_ERROR("bernard", "the earlier export is now in {}", old);
                }
            }
            return std::move(moved).error();
        }
        work_.clear();
        if (!old.empty()) {
            if (const auto removed = files_.removeAll(old); !removed) {
                MUTT_LOG_WARN("bernard", "the earlier export could not be removed: {}", removed.error().text());
            }
        }
        return {};
    }

    const FileSystem& files_;
    const ExportPlan& plan_;
    const ExportOptions& options_;
    std::string target_;
    std::string work_;  // everything is written here first
    std::string program_;
};

}  // namespace

Result<ExportResult> runExport(const FileSystem& files, const ExportPlan& plan, const ExportOptions& options) {
    return Exporter(files, plan, options).run();
}

std::string programFileName(std::string_view gameName) {
    std::string name;
    if (isWindows) {
        for (const char c : gameName) {
            const bool allowed =
                static_cast<unsigned char>(c) >= 0x20 && std::string_view("<>:\"/\\|?*").find(c) == std::string_view::npos;
            name += allowed ? c : '_';
        }
        while (!name.empty() && (name.back() == '.' || name.back() == ' ')) {
            name.pop_back();
        }
        return (name.empty() ? "Game" : name) + ".exe";
    }
    for (const char c : gameName) {
        if (c >= 'A' && c <= 'Z') {
            name += static_cast<char>(c - 'A' + 'a');
        } else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || static_cast<unsigned char>(c) >= 0x80) {
            name += c;
        } else if (!name.empty() && name.back() != '-') {
            name += '-';
        }
    }
    while (!name.empty() && name.back() == '-') {
        name.pop_back();
    }
    return name.empty() ? "game" : name;
}

Result<void> checkProgram(const FileSystem& files, const GameProgram& program) {
    const auto built = files.stamp(program.path);
    if (!built) {
        return Error(ErrorCode::NotFound,
                     std::format("The release build of the game is missing. Build it with:\n{}", program.buildCommand));
    }
    constexpr std::array<std::string_view, 7> extensions{".cpp", ".h", ".hpp", ".cc", ".cxx", ".c", ".inl"};
    for (const std::string& folder : program.sourceFolders) {
        MUTT_TRY_ASSIGN(const auto entries, files.list(folder));
        for (const newfoundland::FolderEntry& entry : entries) {
            const std::string extension = labrador::extensionOf(entry.name);
            if (!entry.isFolder && entry.modifiedNs > built->modifiedNs &&
                std::ranges::find(extensions, extension) != extensions.end()) {
                return Error(ErrorCode::Unavailable,
                             std::format("The release build of the game is older than {}. Build it again with:\n{}",
                                         joinPath(folder, entry.name), program.buildCommand));
            }
        }
    }
    return {};
}

Result<std::string> findProgram(const FileSystem& files, const std::string& programFolder) {
    const std::string name = isWindows ? "whippet.exe" : "whippet";
    // First in an installed copy, then in the build folder of the engine.
    std::vector<std::string> places{"release/" + name, "../../../release/modules/whippet/" + name};
    if (!MUTT_DEV) {
        places.insert(places.begin(), {name, "../whippet/" + name});
    }
    for (const std::string& place : places) {
        const std::string path = joinPath(programFolder, place);
        if (files.isFile(path)) {
            return path;
        }
    }
    return Error(ErrorCode::NotFound,
                 "there is no release build of the program that runs games. Build it with: cmake --build --preset release");
}

}  // namespace mutt::bernard
