#include "mutt/beagle/profiler.h"

#include <algorithm>
#include <chrono>
#include <format>
#include <iterator>

#ifndef _MSC_VER
#include <cxxabi.h>

#include <cstdlib>
#include <memory>
#endif

#include "mutt/basenji/assert.h"

namespace mutt::beagle {
namespace {

thread_local Profiler* current = nullptr;

double realTime() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

constexpr const char* kindNames[] = {"phase", "system", "script", "other"};  // in the order of ProfileKind

std::string jsonText(std::string_view text) {
    std::string result = "\"";
    for (const char c : text) {
        if (c == '"' || c == '\\') {
            result += '\\';
            result += c;
        } else if (static_cast<unsigned char>(c) < 0x20) {
            result += std::format("\\u{:04x}", static_cast<unsigned>(static_cast<unsigned char>(c)));
        } else {
            result += c;
        }
    }
    return result + '"';
}

}  // namespace

std::string plainTypeName(const std::type_info& type) {
    std::string name = type.name();
#ifndef _MSC_VER
    int status = 0;
    const std::unique_ptr<char, decltype(&std::free)> readable(
        abi::__cxa_demangle(type.name(), nullptr, nullptr, &status), &std::free);
    if (status == 0 && readable) {
        name = readable.get();
    }
#endif
    // Arguments of templates can have namespaces of their own.
    const std::size_t arguments = name.find('<');
    const std::size_t space = name.rfind("::", arguments);
    if (space != std::string::npos) {
        return name.substr(space + 2);
    }
    // Microsoft's compiler writes "class Name".
    for (const std::string_view word : {"class ", "struct "}) {
        if (name.starts_with(word)) {
            return name.substr(word.size());
        }
    }
    return name;
}

Profiler::Profiler(std::function<double()> clock) : clock_(clock ? std::move(clock) : realTime) {}

void Profiler::start(int frames) {
    capture_ = {};
    names_.clear();
    remaining_ = std::max(frames, 1);
    recording_ = false;
}

void Profiler::endFrame() {
    MUTT_ASSERT(depth_ == 0);
    ProfileCapture::Frame& frame = capture_.frames.back();
    frame.count = capture_.events.size() - frame.first;
    for (std::size_t i = frame.first; i < capture_.events.size(); ++i) {
        frame.duration += capture_.events[i].depth == 0 ? capture_.events[i].duration : 0.0;
    }
    recording_ = false;
    --remaining_;
}

void Profiler::nextFrame() {
    if (recording_) {
        endFrame();
    }
    if (remaining_ > 0) {
        if (capture_.frames.empty()) {
            origin_ = clock_();
        }
        capture_.frames.push_back({.first = capture_.events.size()});
        recording_ = true;
    }
}

void Profiler::finish() {
    if (recording_) {
        endFrame();
    }
    remaining_ = 0;
}

std::size_t Profiler::begin(std::string_view text, ProfileKind kind) {
    std::pair key(kind, std::string(text));
    auto it = names_.find(key);
    if (it == names_.end()) {
        it = names_.emplace(std::move(key), static_cast<std::uint32_t>(capture_.names.size())).first;
        capture_.names.push_back({std::string(text), kind});
    }
    capture_.events.push_back({.name = it->second, .depth = depth_++, .start = clock_() - origin_});
    return capture_.events.size() - 1;
}

void Profiler::end(std::size_t event) {
    ProfileCapture::Event& ended = capture_.events[event];
    ended.duration = clock_() - origin_ - ended.start;
    --depth_;
}

Profiler* currentProfiler() { return current; }

ProfilerScope::ProfilerScope(Profiler* profiler)
    : before_(std::exchange(current, profiler && profiler->isRecording() ? profiler : nullptr)) {}
ProfilerScope::~ProfilerScope() { current = before_; }

std::vector<ProfileTotal> profileTotals(const ProfileCapture& capture, ProfileKind kind) {
    std::vector<ProfileTotal> totals(capture.names.size());
    std::vector<std::size_t> open;  // the events around the current one
    for (std::size_t i = 0; i < capture.events.size(); ++i) {
        const ProfileCapture::Event& event = capture.events[i];
        open.resize(event.depth);
        ProfileTotal& total = totals[event.name];
        ++total.calls;
        total.ownSeconds += event.duration;
        if (!open.empty()) {
            totals[capture.events[open.back()].name].ownSeconds -= event.duration;
        }
        if (std::ranges::none_of(open, [&](std::size_t other) { return capture.events[other].name == event.name; })) {
            total.seconds += event.duration;
        }
        open.push_back(i);
    }
    std::vector<ProfileTotal> result;
    for (std::size_t i = 0; i < totals.size(); ++i) {
        if (capture.names[i].kind == kind) {
            totals[i].name = capture.names[i].text;
            totals[i].ownSeconds = std::max(totals[i].ownSeconds, 0.0);
            result.push_back(std::move(totals[i]));
        }
    }
    std::ranges::stable_sort(result, std::greater<>(), &ProfileTotal::seconds);
    return result;
}

std::vector<ProfileNode> profileTree(const ProfileCapture& capture, std::size_t frame) {
    ProfileNode root;
    if (frame >= capture.frames.size()) {
        return {};
    }
    const ProfileCapture::Frame& range = capture.frames[frame];
    // Places in the lists, because the lists grow.
    std::vector<std::size_t> path;
    for (std::size_t i = range.first; i < range.first + range.count; ++i) {
        const ProfileCapture::Event& event = capture.events[i];
        path.resize(event.depth);
        ProfileNode* parent = &root;
        for (const std::size_t place : path) {
            parent = &parent->inside[place];
        }
        const std::string& name = capture.names[event.name].text;
        auto it = std::ranges::find(parent->inside, name, &ProfileNode::name);
        if (it == parent->inside.end()) {
            it = parent->inside.insert(it, ProfileNode{name, 0, 0.0, {}});
        }
        ++it->calls;
        it->seconds += event.duration;
        path.push_back(static_cast<std::size_t>(it - parent->inside.begin()));
    }
    return std::move(root.inside);
}

std::string chromeTrace(const ProfileCapture& capture) {
    // Frames have a row of their own above the scopes.
    std::string text =
        "{\"displayTimeUnit\":\"ms\",\"traceEvents\":[\n"
        "{\"name\":\"thread_name\",\"ph\":\"M\",\"pid\":1,\"tid\":1,\"args\":{\"name\":\"Frames\"}},\n"
        "{\"name\":\"thread_name\",\"ph\":\"M\",\"pid\":1,\"tid\":2,\"args\":{\"name\":\"Main thread\"}}";
    const auto add = [&](const std::string& name, const char* kind, int row, double start, double duration) {
        // In microseconds.
        std::format_to(std::back_inserter(text),
                       ",\n{{\"name\":{},\"cat\":\"{}\",\"ph\":\"X\",\"pid\":1,\"tid\":{},\"ts\":{:.3f},\"dur\":{:.3f}}}",
                       name, kind, row, start * 1e6, duration * 1e6);
    };
    for (std::size_t i = 0; i < capture.frames.size(); ++i) {
        const ProfileCapture::Frame& frame = capture.frames[i];
        if (frame.count == 0) {
            continue;
        }
        const double start = capture.events[frame.first].start;
        double end = start;
        for (std::size_t j = frame.first; j < frame.first + frame.count; ++j) {
            end = std::max(end, capture.events[j].start + capture.events[j].duration);
        }
        add(std::format("\"Frame {}\"", i + 1), "frame", 1, start, end - start);
    }
    std::vector<std::string> names;
    for (const ProfileCapture::Name& name : capture.names) {
        names.push_back(jsonText(name.text));
    }
    for (const ProfileCapture::Event& event : capture.events) {
        add(names[event.name], kindNames[static_cast<std::size_t>(capture.names[event.name].kind)], 2, event.start,
            event.duration);
    }
    return text + "\n]}\n";
}

}  // namespace mutt::beagle
