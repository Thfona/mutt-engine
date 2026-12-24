#include "mutt/newfoundland/thread.h"

#include <SDL3/SDL_thread.h>

namespace mutt::newfoundland {

ThreadCleanup::~ThreadCleanup() { SDL_CleanupTLS(); }

}  // namespace mutt::newfoundland
