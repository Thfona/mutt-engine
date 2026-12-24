#include "mutt/shepherd/preferences.h"

#include <algorithm>
#include <cmath>

#include "mutt/beagle/log.h"
#include "mutt/collie/value.h"

namespace mutt::shepherd {
namespace {

constexpr const char* fileName = "preferences.json";
constexpr const char* format = "mutt.preferences";
constexpr int version = 1;

void replaceAll(std::string& text, std::string_view from, const std::string& to) {
    for (auto at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) {
        text.replace(at, from.size(), to);
    }
}

}  // namespace

Preferences loadPreferences(const newfoundland::FileSystem& files, const std::string& userFolder) {
    Preferences preferences;
    const std::string path = newfoundland::joinPath(userFolder, fileName);
    if (!files.isFile(path)) {
        return preferences;
    }
    const auto text = files.readText(path);
    const auto file = text ? collie::parseFile(*text, format, version) : Result<collie::Object>(text.error());
    if (!file) {
        MUTT_LOG_WARN("shepherd", "the preferences could not be read: {}", file.error().text());
        return preferences;
    }
    if (const collie::Value* command = file->find("scriptCommand"); command && command->asString()) {
        preferences.scriptCommand = *command->asString();
    }
    const auto readSeconds = [&](const char* key, float& target) {
        if (const collie::Value* value = file->find(key); value && value->isNumber()) {
            const auto seconds = static_cast<float>(value->number());
            if (std::isfinite(seconds) && seconds >= 0.0f) {
                target = std::min(seconds, 3600.0f);
            }
        }
    };
    readSeconds("scriptTimeLimit", preferences.scriptTimeLimit);
    readSeconds("recoveryInterval", preferences.recoveryInterval);
    return preferences;
}

Result<void> savePreferences(const newfoundland::FileSystem& files, const std::string& userFolder,
                             const Preferences& preferences) {
    collie::Object file = collie::makeFile(format, version);
    file.set("scriptCommand", preferences.scriptCommand);
    file.set("scriptTimeLimit", preferences.scriptTimeLimit);
    file.set("recoveryInterval", preferences.recoveryInterval);
    MUTT_TRY_ASSIGN(const std::string text, collie::write(std::move(file)));
    return files.writeAtomic(newfoundland::joinPath(userFolder, fileName), std::string_view(text));
}

std::vector<std::string> commandFor(const std::string& command, const std::string& file, int line) {
    std::vector<std::string> parts;
    std::string part;
    bool quoted = false;
    bool any = false;  // "" is an argument as well
    const auto finish = [&] {
        if (any) {
            parts.push_back(part);
        }
        part.clear();
        any = false;
    };
    for (const char c : command) {
        if (c == '"') {
            quoted = !quoted;
            any = true;
        } else if (c == ' ' && !quoted) {
            finish();
        } else {
            part += c;
            any = true;
        }
    }
    finish();
    if (parts.empty()) {
        return parts;
    }
    if (command.find("{file}") == std::string::npos) {
        parts.emplace_back("{file}");
    }
    for (std::string& item : parts) {
        // The file comes last, because its name could contain {line}.
        replaceAll(item, "{line}", std::to_string(std::max(line, 1)));
        replaceAll(item, "{file}", file);
    }
    return parts;
}

}  // namespace mutt::shepherd
