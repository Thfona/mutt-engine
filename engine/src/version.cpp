#include "mutt/engine/version.h"

namespace mutt {

std::string_view engineVersion() { return MUTT_VERSION; }

}  // namespace mutt
