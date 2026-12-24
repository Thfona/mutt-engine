#include "mutt/shepherd/log_view.h"

#include "mutt/shepherd/inspection.h"

namespace mutt::shepherd {

using beagle::LogMessage;
using beagle::Severity;

bool LogFilter::accepts(const LogMessage& message) const {
    const bool shown = message.severity == Severity::Error     ? errors
                       : message.severity == Severity::Warning ? warnings
                                                               : info;
    return shown && (category.empty() || message.category == category) && matchesSearch(message.text, text);
}

namespace {

int& countOf(LogHistory::Counts& counts, Severity severity) {
    return severity == Severity::Error ? counts.errors : severity == Severity::Warning ? counts.warnings : counts.info;
}

}  // namespace

void LogHistory::write(const LogMessage& message) {
    const std::scoped_lock lock(mutex_);
    ++version_;
    ++countOf(counts_, message.severity);
    if (!entries_.empty()) {
        LogEntry& last = entries_.back();
        if (last.message.severity == message.severity && last.message.category == message.category &&
            last.message.text == message.text) {
            ++last.count;
            return;
        }
    }
    entries_.push_back({message, 1, nextNumber_++});
    if (entries_.size() > limit) {
        countOf(counts_, entries_.front().message.severity) -= entries_.front().count;
        entries_.pop_front();
    }
}

void LogHistory::clear() {
    const std::scoped_lock lock(mutex_);
    ++version_;
    entries_.clear();
    counts_ = {};
}

std::uint64_t LogHistory::version() const {
    const std::scoped_lock lock(mutex_);
    return version_;
}

std::vector<LogEntry> LogHistory::entries(const LogFilter& filter) const {
    const std::scoped_lock lock(mutex_);
    std::vector<LogEntry> result;
    for (const LogEntry& entry : entries_) {
        if (filter.accepts(entry.message)) {
            result.push_back(entry);
        }
    }
    return result;
}

std::set<std::string> LogHistory::categories() const {
    const std::scoped_lock lock(mutex_);
    std::set<std::string> result;
    for (const LogEntry& entry : entries_) {
        result.insert(entry.message.category);
    }
    return result;
}

LogHistory::Counts LogHistory::counts() const {
    const std::scoped_lock lock(mutex_);
    return counts_;
}

std::optional<AssetPlace> assetNamedIn(const labrador::AssetIndex& index, std::string_view text) {
    // A message about a mistake can name the file that uses the wrong one first. The one with a line is meant.
    std::optional<AssetPlace> first;
    for (auto start = text.find("res://"); start != std::string_view::npos; start = text.find("res://", start + 1)) {
        // Names can contain spaces, so the longest that exists is meant.
        const std::string_view rest = text.substr(start, text.find('\n', start) - start);
        for (std::size_t length = rest.size(); length > 0; --length) {
            if (!index.find(rest.substr(0, length))) {
                continue;
            }
            AssetPlace place{std::string(rest.substr(0, length))};
            if (const std::string_view after = rest.substr(length); after.starts_with(':')) {
                std::from_chars(after.data() + 1, after.data() + after.size(), place.line);
            }
            if (place.line > 0) {
                return place;
            }
            if (!first) {
                first = std::move(place);
            }
            break;
        }
    }
    return first;
}

Id64 objectNamedIn(const SceneObjects& scene, std::string_view text) {
    // Any two quotes can be the pair around a name, because names may contain quotes as well.
    for (std::size_t start = text.find('"'); start != std::string_view::npos; start = text.find('"', start + 1)) {
        for (std::size_t end = text.find('"', start + 1); end != std::string_view::npos;
             end = text.find('"', end + 1)) {
            if (const auto* object = scene.world().findByName(text.substr(start + 1, end - start - 1))) {
                return object->fileId();
            }
        }
    }
    return {};
}

}  // namespace mutt::shepherd
