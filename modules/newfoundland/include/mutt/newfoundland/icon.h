#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "mutt/basenji/result.h"

namespace mutt::newfoundland {

// The width of a square PNG. Others are an error.
Result<int> iconSize(std::span<const std::byte> png);

// A smaller or larger copy of a square PNG. Each new pixel is the average of what it covers.
Result<std::vector<std::byte>> scaleIcon(std::span<const std::byte> png, int size);

}  // namespace mutt::newfoundland
