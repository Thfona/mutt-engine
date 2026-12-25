#include "mutt/greyhound/window_service.h"

#include <format>
#include <utility>
#include <variant>

#include "mutt/beagle/log.h"

namespace mutt::greyhound {

using newfoundland::PlatformEvent;

namespace {

constexpr float secondsUntilHidden = 2.0f;

class UpdateWindow final : public corgi::System {
public:
    explicit UpdateWindow(WindowService& window) : window_(window) {}
    corgi::Phase phase() const override { return corgi::Phase::Input; }
    void run(corgi::World&, const corgi::FrameTime& time) override { window_.update(time.unscaledDelta); }

private:
    WindowService& window_;
};

}  // namespace

void registerCursorMode(collie::TypeRegistry& registry) {
    registry.enum_<CursorMode>("CursorMode")
        .description("When the mouse cursor is shown. With \"autoHide\", it is hidden while the mouse is not used.")
        .value("visible", CursorMode::Visible)
        .value("hidden", CursorMode::Hidden)
        .value("autoHide", CursorMode::AutoHide);
}

WindowService::WindowService(const corgi::World& world, newfoundland::Platform& platform, newfoundland::WindowId window,
                             WindowOptions options)
    : platform_(platform),
      window_(window),
      cursor_(options.cursor),
      maxFps_(options.maxFps),
      verticalSync_(std::move(options.verticalSync)),
      plays_(!world.isEditMode()) {}

WindowService::~WindowService() {
    if (plays_) {
        platform_.setCursorVisible(true);
    }
}

void WindowService::setFullscreen(bool fullscreen) {
    if (!plays_ || fullscreen == isFullscreen()) {
        return;
    }
    if (const auto result = platform_.setFullscreen(window_, fullscreen); !result) {
        MUTT_LOG_WARN("greyhound", "the window was not changed: {}", result.error().text());
    }
}

void WindowService::setCursor(CursorMode mode) {
    cursor_ = mode;
    idle_ = 0.0f;
}

void WindowService::setVsync(bool on) {
    if (!plays_ || on == vsync()) {
        return;
    }
    if (!platform_.ownsWindow()) {
        MUTT_LOG_WARN("greyhound", "a game cannot change vertical sync while it runs in the editor");
        return;
    }
    if (!verticalSync_.set) {
        return;
    }
    if (const auto result = verticalSync_.set(on); !result) {
        MUTT_LOG_WARN("greyhound", "vertical sync was not changed: {}", result.error().text());
    }
}

Result<void> WindowService::setMaxFps(int fps) {
    if (fps < 0 || fps > highestMaxFps) {
        return Error(ErrorCode::InvalidArgument,
                     std::format("the frame rate limit must be from 0 to {}, not {}", highestMaxFps, fps));
    }
    if (!plays_ || fps == maxFps_) {
        return {};
    }
    if (!platform_.ownsWindow()) {
        MUTT_LOG_WARN("greyhound", "a game cannot limit the frame rate while it runs in the editor");
        return {};
    }
    maxFps_ = fps;
    return {};
}

void WindowService::update(float seconds) {
    idle_ += seconds;
    for (const PlatformEvent& event : platform_.events()) {
        if (std::holds_alternative<newfoundland::MouseMoveEvent>(event) ||
            std::holds_alternative<newfoundland::MouseButtonEvent>(event) ||
            std::holds_alternative<newfoundland::MouseWheelEvent>(event)) {
            idle_ = 0.0f;
        } else if (const auto* focus = std::get_if<newfoundland::WindowFocusEvent>(&event)) {
            focused_ = focus->focused;
        }
    }
    const bool visible = !focused_ || cursor_ == CursorMode::Visible ||
                         (cursor_ == CursorMode::AutoHide && idle_ < secondsUntilHidden);
    if (plays_ && visible != visible_) {
        platform_.setCursorVisible(visible);
        visible_ = visible;
    }
}

void addWindow(corgi::World& world, newfoundland::Platform& platform, newfoundland::WindowId window,
               WindowOptions options) {
    world.addSystem<UpdateWindow>(world.addService<WindowService>(world, platform, window, std::move(options)));
}

}  // namespace mutt::greyhound
