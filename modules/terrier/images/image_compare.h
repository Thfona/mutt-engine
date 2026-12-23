#pragma once

#include <string>

#include "mutt/dalmatian/image.h"
#include "mutt/dalmatian/view.h"
#include "mutt/terrier/headless_engine.h"

namespace mutt::terrier {

// Draws the world of the engine to a texture.
dalmatian::Image drawImage(HeadlessEngine& engine, dalmatian::GpuDevice& gpu, dalmatian::PixelSize size);

// Runs a frame of the engine, and returns the whole picture with the UI.
dalmatian::Image drawFrame(HeadlessEngine& engine, dalmatian::GpuDevice& gpu, dalmatian::PixelSize size);

// Compares with references/<name>.png. At most 0.1% of the pixels may differ by more than 2 out of 255 in any channel.
// Returns what is wrong, or nothing. The actual and a difference image are then saved in the build folder.
std::string compareWithReference(const dalmatian::Image& actual, const std::string& name);

}  // namespace mutt::terrier
