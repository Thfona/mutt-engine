#pragma once

// Not a public header. Only Dalmatian, Basset, and Shepherd may include it (docs/specs/mutt.md §1.3).

#include <SDL3/SDL.h>

#include <functional>

#include "mutt/newfoundland/platform.h"

namespace mutt::newfoundland::interop {

// Returns nullptr if the platform is not the SDL one, or the window does not exist.
SDL_Window* sdlWindow(Platform& platform, WindowId window);
// Called with every event before it is translated, for a library that reads SDL's events itself. Does nothing if the
// platform is not the SDL one. An empty function removes it.
void setEventHook(Platform& platform, std::function<void(const SDL_Event&)> hook);

}  // namespace mutt::newfoundland::interop
