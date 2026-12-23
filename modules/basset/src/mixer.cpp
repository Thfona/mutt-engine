#include "mixer.h"

#include <format>

#include "mutt/beagle/log.h"

namespace mutt::basset {

MixerLibrary::MixerLibrary() {
    if (!MIX_Init()) {
        MUTT_LOG_ERROR("basset", "{}", mixerError(ErrorCode::Unavailable, "sound cannot be used").text());
    }
}

MixerLibrary::~MixerLibrary() { MIX_Quit(); }

Error mixerError(ErrorCode code, std::string_view what) {
    return Error(code, std::format("{}: {}", what, SDL_GetError()));
}

}  // namespace mutt::basset
