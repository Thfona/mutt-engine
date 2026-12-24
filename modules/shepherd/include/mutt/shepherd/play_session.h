#pragma once

#include <memory>
#include <string>

#include "mutt/beagle/profiler.h"
#include "mutt/beagle/statistics.h"
#include "mutt/engine/engine.h"
#include "mutt/shepherd/scene_objects.h"

namespace mutt::shepherd {

class Document;

// The game while it runs in the editor. It has a world of its own, so the open scene is never involved. Destroying the
// session ends the game. See docs/specs/shepherd.md §5.
class PlaySession final : public SceneObjects {
public:
    // Runs the open scene, including unsaved changes. The engine must outlive the session, and runs one at a time.
    static Result<std::unique_ptr<PlaySession>> playScene(Engine& engine, const Document& document);
    // Runs the project's first scene from its file.
    static Result<std::unique_ptr<PlaySession>> playProject(Engine& engine);
    ~PlaySession();

    // Where the game is drawn.
    void setTarget(const dalmatian::RenderTarget& target);
    // Runs everything of a frame but drawing. Returns false once the game has ended itself.
    bool update(double elapsedSeconds);
    // Between beginFrame and endFrame of the device only.
    void draw();

    // Stops everything but drawing.
    void setSuspended(bool suspended);
    bool isSuspended() const { return engine_.loop().isSuspended(); }
    // While suspended, runs one fixed step and one update of the same length.
    void step();

    // Of the game alone. A frame is complete when the next one begins, and none is counted while the game is suspended.
    const beagle::Statistics& statistics() const { return statistics_; }
    // Records the same frames there. It must live as long.
    void setProfiler(beagle::Profiler* profiler) { profiler_ = profiler; }

private:
    explicit PlaySession(Engine& engine);

    Engine& engine_;
    beagle::Statistics statistics_;
    beagle::Profiler* profiler_ = nullptr;
    bool counting_ = false;
    bool stepping_ = false;
};

}  // namespace mutt::shepherd
