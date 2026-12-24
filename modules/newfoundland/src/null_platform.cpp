#include <utility>

#include "mutt/newfoundland/platform.h"

namespace mutt::newfoundland {

Result<WindowId> NullPlatform::createWindow(const WindowDesc& desc) {
    const auto id = static_cast<WindowId>(nextWindow_++);
    windows_[id] = {desc.width, desc.height};
    titles_[id] = desc.title;
    fullscreen_[id] = desc.fullscreen;
    return id;
}

void NullPlatform::destroyWindow(WindowId window) {
    windows_.erase(window);
}

PixelSize NullPlatform::windowSize(WindowId window) const {
    const auto it = windows_.find(window);
    return it != windows_.end() ? it->second : PixelSize{};
}

// A game without a window may ask as well.
Result<void> NullPlatform::setFullscreen(WindowId window, bool fullscreen) {
    fullscreen_[window] = fullscreen;
    return {};
}

bool NullPlatform::isFullscreen(WindowId window) const {
    const auto it = fullscreen_.find(window);
    return it != fullscreen_.end() && it->second;
}

std::span<const PlatformEvent> NullPlatform::pumpEvents() {
    current_.clear();
    std::swap(current_, queued_);
    for (const PlatformEvent& event : current_) {
        if (const auto* resized = std::get_if<WindowResizedEvent>(&event)) {
            windows_[resized->window] = resized->size;
        }
    }
    return current_;
}

void NullPlatform::showError(std::string_view title, std::string_view text) {
    shownErrors_.push_back(std::string(title) + ": " + std::string(text));
}

void NullPlatform::setWindowTitle(WindowId window, const std::string& title) {
    titles_[window] = title;
}

std::string NullPlatform::windowTitle(WindowId window) const {
    const auto it = titles_.find(window);
    return it != titles_.end() ? it->second : std::string();
}

std::string NullPlatform::keyLabel(Key key) const {
    const auto it = keyLabels_.find(key);
    return it != keyLabels_.end() ? it->second : std::string();
}

std::string NullPlatform::buttonLabel(GamepadButton button) const {
    const auto it = buttonLabels_.find(button);
    return it != buttonLabels_.end() ? it->second : std::string();
}

Result<void> NullPlatform::setClipboardText(const std::string& text) {
    clipboard_ = text;
    return {};
}

void NullPlatform::openFileDialog(WindowId, const std::string&, const std::string&, const std::vector<std::string>&) {
    push(FileChosenEvent{{}, "there is no display"});
}

void NullPlatform::openFolderDialog(WindowId, const std::string&) {
    push(FolderChosenEvent{{}, "there is no display"});
}

Result<void> NullPlatform::openExternally(const std::string& path) {
    openedFiles_.push_back(path);
    return {};
}

Result<void> NullPlatform::runCommand(const std::vector<std::string>& arguments) {
    commands_.push_back(arguments);
    return {};
}

void NullPlatform::push(PlatformEvent event) {
    queued_.push_back(std::move(event));
}

std::unique_ptr<NullPlatform> createNullPlatform() {
    return std::make_unique<NullPlatform>();
}

}  // namespace mutt::newfoundland
