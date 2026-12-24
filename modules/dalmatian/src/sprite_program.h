#pragma once

#include "mutt/dalmatian/gpu_device.h"

namespace mutt::dalmatian {

// A program that draws SpriteInstances with these pixels.
ProgramDesc spriteProgram(const ShaderCode& fragment);

}  // namespace mutt::dalmatian
