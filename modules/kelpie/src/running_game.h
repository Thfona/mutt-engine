#pragma once

#include <memory>
#include <set>
#include <string>
#include <vector>

#include "mutt/dalmatian/gpu_device.h"
#include "mutt/engine/engine.h"
#include "mutt/kelpie/workspace.h"
#include "mutt/newfoundland/platform.h"
#include "mutt/shepherd/scene_objects.h"

// A game that an assistant plays. See docs/specs/kelpie.md §3.4.

namespace mutt::kelpie {

struct GameStart {
    // Empty for the first scene of the project.
    std::string scene{};
    // What the game believes to be the size of its window.
    newfoundland::PixelSize size{};
    bool keepSaves = false;
};

// It has an engine of its own, so that it cannot disturb the tools that edit. There is no window and no sound, and time
// only passes in frames of the same length.
class RunningGame {
public:
    static constexpr double secondsPerFrame = 1.0 / 60.0;

    // The device must outlive the game. Runs the first frame as well.
    static Result<std::unique_ptr<RunningGame>> start(const WorkspaceOptions& options, dalmatian::GpuDevice* gpu,
                                                      std::string name, const GameStart& how);
    ~RunningGame();
    RunningGame(const RunningGame&) = delete;
    RunningGame& operator=(const RunningGame&) = delete;

    const std::string& name() const { return name_; }
    const shepherd::SceneObjects& objects() const { return *objects_; }

    // The input stays pressed until it is released. Names are those of the project file, such as "key:Space".
    static Result<void> checkInput(const std::string& input);
    void setPressed(const std::string& input, bool pressed);
    // In pixels from the top left of the window.
    void movePointer(Vec2 position);
    // Returns false if no text field waits for text. It is then lost, as in a real game.
    bool type(const std::string& text);
    const std::set<std::string>& held() const { return held_; }

    // Loads files that have changed again, and runs changed scripts, as in the editor.
    void takeChanges();
    // Returns false once the game has ended itself. Nothing runs after that.
    bool runFrame();
    bool hasEnded() const { return hasEnded_; }
    int frames() const { return frames_; }

    // What the player saw in the last frame.
    Result<std::vector<std::byte>> picture();

private:
    RunningGame() = default;

    std::string name_;
    std::unique_ptr<newfoundland::NullPlatform> platform_ = newfoundland::createNullPlatform();
    std::unique_ptr<Engine> engine_;
    std::unique_ptr<shepherd::SceneObjects> objects_;
    newfoundland::PixelSize size_{};
    dalmatian::TextureId texture_ = dalmatian::TextureId::None;
    std::set<std::string> held_;
    Vec2 pointer_{};
    newfoundland::GamepadId gamepads_ = 0;  // how many are connected
    bool hasEnded_ = false;
    int frames_ = 0;
};

}  // namespace mutt::kelpie
