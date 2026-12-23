#pragma once

// Not a public header. Only Dalmatian, Basset, and Shepherd may include it (docs/specs/mutt.md §1.3).

#include <SDL3/SDL.h>

#include "mutt/newfoundland/platform.h"

namespace mutt::newfoundland::interop {

// Returns nullptr if the platform is not the SDL one, or the window does not exist.
SDL_Window* sdlWindow(Platform& platform, WindowId window);

}  // namespace mutt::newfoundland::interop
