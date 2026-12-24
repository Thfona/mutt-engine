#include "mutt/basset/audio_listener.h"

#include "mutt/basset/audio_service.h"
#include "mutt/corgi/world.h"

namespace mutt::basset {

void AudioListener::OnEnable() { enabledAs_ = world().service<AudioService>()->nextListener(); }

}  // namespace mutt::basset
