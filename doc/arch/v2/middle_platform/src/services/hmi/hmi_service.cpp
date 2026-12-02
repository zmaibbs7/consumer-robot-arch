#include "services/hmi/hmi_service.hpp"

namespace cbot::services {

LedPattern HmiService::ResolveLed(const core::RobotState& state) const noexcept {
  // Highest priority: safety/fault > pairing > working > standby.
  if (state.safety.hw_estop_latched || state.task.top_state == core::TopState::kEmergencyStop ||
      state.task.top_state == core::TopState::kFault) {
    return LedPattern::kRedFlash;
  }
  if (state.task.top_state == core::TopState::kPairNet) {
    return LedPattern::kBlueBlink;
  }
  if (state.task.top_state == core::TopState::kWorking) {
    return LedPattern::kGreenBreathing;
  }
  return LedPattern::kGreenSolid;
}

}  // namespace cbot::services
