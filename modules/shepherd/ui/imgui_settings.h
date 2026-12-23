#pragma once

// Included by imgui.h in place of its own settings.

#include "mutt/basenji/assert.h"

// Mistakes in using the library are found by the tests, like every other failed check.
#define IM_ASSERT(expression) MUTT_ASSERT_MSG(expression, "in the user interface")

#define IMGUI_DISABLE_OBSOLETE_FUNCTIONS
#define IMGUI_DISABLE_DEMO_WINDOWS
