#include "steps.h"

#include <algorithm>
#include <map>

#include "mutt/shepherd/document.h"

namespace mutt::kelpie {
namespace {

// The same limits as in the editor.
constexpr std::size_t mostSteps = 500;
constexpr std::size_t mostBytes = 256 * 1024 * 1024;
constexpr std::string_view root = "res://";

// Where a file is after a move.
std::string moved(const std::string& path, const shepherd::FileMove& move) {
    if (path == move.from || path.starts_with(move.from + "/")) {
        return move.to + path.substr(move.from.size());
    }
    return path == move.from + ".meta" ? move.to + ".meta" : path;
}

}  // namespace

std::size_t Step::size() const {
    std::size_t bytes = sizeof(Step) + name.size();
    for (const shepherd::FileMove& move : moves) {
        bytes += move.from.size() + move.to.size();
    }
    for (const shepherd::TextPatch& text : texts) {
        bytes += text.path.size() + text.before.size() + text.after.size();
    }
    for (const auto& [path, text] : made) {
        bytes += path.size() + (text ? text->size() : 0);
    }
    return bytes;
}

void Steps::add(Step step) {
    follow(step.moves, step.texts);
    undone_.clear();
    done_.push_back(std::move(step));
    std::size_t bytes = 0;
    for (const Step& each : done_) {
        bytes += each.size();
    }
    // The new one always stays.
    while (done_.size() > 1 && (done_.size() > mostSteps || bytes > mostBytes)) {
        bytes -= done_.front().size();
        done_.pop_front();
    }
}

void Steps::follow(const std::vector<shepherd::FileMove>& moves, const std::vector<shepherd::TextPatch>& texts) {
    auto& known = workspace_.knownTexts();
    for (const shepherd::FileMove& move : moves) {
        std::map<std::string, std::string> next;
        for (auto& [path, text] : known) {
            next.insert_or_assign(std::string(root) + moved(path.substr(root.size()), move), std::move(text));
        }
        known = std::move(next);
    }
    for (const shepherd::TextPatch& text : texts) {
        const auto found = known.find(std::string(root) + text.path);
        if (found != known.end() && found->second == text.before) {
            found->second = text.after;
        }
    }
}

Result<void> Steps::checkMade(const Step& step) const {
    for (const auto& [path, text] : step.made) {
        const std::string full = newfoundland::joinPath(workspace_.options().folder, path);
        if (!text) {
            MUTT_TRY_ASSIGN(const auto entries, workspace_.files().list(full));
            if (!entries.empty()) {
                return Error(ErrorCode::Unavailable, "something was put into the folder " + path);
            }
            continue;
        }
        const auto now = workspace_.files().readText(full);
        if (!now || *now != *text) {
            return Error(ErrorCode::Unavailable, "another program has changed " + path);
        }
    }
    return {};
}

Result<void> Steps::carryOut(const Step& step, bool forward) {
    shepherd::Command command{.name = step.name, .moves = step.moves, .texts = step.texts};
    if (!forward) {
        MUTT_TRY(checkMade(step));
        std::ranges::reverse(command.moves);
        std::ranges::reverse(command.texts);
        for (shepherd::FileMove& move : command.moves) {
            std::swap(move.from, move.to);
        }
        for (shepherd::TextPatch& text : command.texts) {
            std::swap(text.before, text.after);
            // Moves always come first, so the file is back in its old place by then.
            for (const shepherd::FileMove& move : command.moves) {
                text.path = moved(text.path, move);
            }
        }
    }
    shepherd::Document document(workspace_.engine());
    MUTT_TRY(document.changeFiles(command));
    follow(command.moves, command.texts);
    return {};
}

Result<std::string> Steps::undo() {
    if (done_.empty()) {
        return Error(ErrorCode::NotFound, "there is nothing to undo. Only steps of this program can be undone");
    }
    Step step = std::move(done_.back());
    done_.pop_back();
    if (auto result = carryOut(step, false); !result) {
        return std::move(result).error().withContext("\"" + step.name + "\" cannot be undone any more, and was forgotten");
    }
    undone_.push_back(std::move(step));
    return undone_.back().name;
}

Result<std::string> Steps::redo() {
    if (undone_.empty()) {
        return Error(ErrorCode::NotFound, "there is nothing to redo");
    }
    Step step = std::move(undone_.back());
    undone_.pop_back();
    if (auto result = carryOut(step, true); !result) {
        undone_.clear();
        return std::move(result).error().withContext("\"" + step.name + "\" cannot be redone any more, and was forgotten");
    }
    done_.push_back(std::move(step));
    return done_.back().name;
}

}  // namespace mutt::kelpie
