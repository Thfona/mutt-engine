#include "mutt/greyhound/time_service.h"

#include <cmath>

namespace mutt::greyhound {

Result<void> TimeService::setTimeScale(float scale) {
    if (!std::isfinite(scale) || scale < 0.0f) {
        return Error(ErrorCode::InvalidArgument, "timeScale must be 0 or greater");
    }
    timeScale_ = scale;
    return {};
}

}  // namespace mutt::greyhound
