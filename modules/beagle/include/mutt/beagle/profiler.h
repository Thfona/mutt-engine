#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <typeinfo>
#include <utility>
#include <vector>

// Records what a few frames spend their time on. See docs/specs/beagle.md §3.2.

namespace mutt::beagle {

enum class ProfileKind : std::uint8_t { Phase, System, Script, Other };

struct ProfileCapture {
    struct Name {
        std::string text;
        ProfileKind kind = ProfileKind::Other;
    };
    // One run of a scope. Those inside it follow it, with a greater depth. Times are in seconds.
    struct Event {
        std::uint32_t name = 0;
        std::uint32_t depth = 0;
        double start = 0.0;  // since the beginning of the capture
        double duration = 0.0;
    };
    struct Frame {
        std::size_t first = 0;
        std::size_t count = 0;
        double duration = 0.0;  // of its outermost scopes together
    };
    std::vector<Name> names;
    std::vector<Event> events;
    std::vector<Frame> frames;
};

struct ProfileTotal {
    std::string name;
    std::size_t calls = 0;
    double seconds = 0.0;
    // Without the scopes inside it.
    double ownSeconds = 0.0;
};
// Of all frames, with the longest first. A scope inside another of the same name does not count again in `seconds`.
std::vector<ProfileTotal> profileTotals(const ProfileCapture& capture, ProfileKind kind);

// The scopes of one frame. Those with the same name and place are one, in the order in which they first ran.
struct ProfileNode {
    std::string name;
    std::size_t calls = 0;
    double seconds = 0.0;
    std::vector<ProfileNode> inside;
};
std::vector<ProfileNode> profileTree(const ProfileCapture& capture, std::size_t frame);

// A file for chrome://tracing, Perfetto, and similar tools.
std::string chromeTrace(const ProfileCapture& capture);

// The name of a class without its namespace, for people.
std::string plainTypeName(const std::type_info& type);

// Used by one thread. Like Statistics, whoever wants to know owns one and opens a ProfilerScope.
class Profiler {
public:
    static constexpr int usualFrames = 120;

    // The clock returns seconds. By default, it is the real one.
    explicit Profiler(std::function<double()> clock = {});

    // Records this many frames, beginning with the next one. The capture before is forgotten.
    void start(int frames = usualFrames);
    // Whether there are frames left to record.
    bool isCapturing() const { return remaining_ > 0; }
    // Ends the frame before, and begins another. Not inside a scope.
    void nextFrame();
    // Ends the capture early, with the frames that there are.
    void finish();
    const ProfileCapture& capture() const { return capture_; }

    // For ProfileScope.
    std::size_t begin(std::string_view name, ProfileKind kind);
    void end(std::size_t event);
    bool isRecording() const { return recording_; }

private:
    void endFrame();

    std::function<double()> clock_;
    ProfileCapture capture_;
    std::map<std::pair<ProfileKind, std::string>, std::uint32_t, std::less<>> names_;
    int remaining_ = 0;
    bool recording_ = false;
    std::uint32_t depth_ = 0;
    double origin_ = 0.0;
};

// Where scopes are recorded on this thread. nullptr if no frame is recorded, which is all that a scope checks then.
Profiler* currentProfiler();

// Lets scopes record somewhere until its end, if a frame is recorded there.
class ProfilerScope {
public:
    explicit ProfilerScope(Profiler* profiler);
    ~ProfilerScope();
    ProfilerScope(const ProfilerScope&) = delete;
    ProfilerScope& operator=(const ProfilerScope&) = delete;

private:
    Profiler* before_;
};

// Records the time until its end.
class ProfileScope {
public:
    // The function returns the name. It only runs if the name is needed.
    template <class Function>
    ProfileScope(ProfileKind kind, Function&& name) : profiler_(currentProfiler()) {
        if (profiler_) {
            event_ = profiler_->begin(std::forward<Function>(name)(), kind);
        }
    }
    ~ProfileScope() {
        if (profiler_) {
            profiler_->end(event_);
        }
    }
    ProfileScope(const ProfileScope&) = delete;
    ProfileScope& operator=(const ProfileScope&) = delete;

private:
    Profiler* profiler_;
    std::size_t event_ = 0;
};

}  // namespace mutt::beagle

// People read the names, so they do not mention modules. In release builds, these do nothing.
#if MUTT_DEV
#define MUTT_PROFILE_JOIN2(a, b) a##b
#define MUTT_PROFILE_JOIN(a, b) MUTT_PROFILE_JOIN2(a, b)
// Measures the time until the end of the block.
#define MUTT_PROFILE_SCOPE(name) MUTT_PROFILE_SCOPE_AS(Other, name)
// The same for something of another ProfileKind. The name is only evaluated while a frame is recorded.
#define MUTT_PROFILE_SCOPE_AS(kind, name)                                                 \
    const ::mutt::beagle::ProfileScope MUTT_PROFILE_JOIN(muttProfile, __LINE__)(          \
        ::mutt::beagle::ProfileKind::kind, [&] { return name; })
#else
#define MUTT_PROFILE_SCOPE(name) static_cast<void>(0)
#define MUTT_PROFILE_SCOPE_AS(kind, name) static_cast<void>(0)
#endif
