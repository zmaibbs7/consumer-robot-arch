#include "biz/common/common_rules.hpp"

namespace cbot::biz {

bool CommonRules::ShouldAutoDockForBattery(const core::RobotState& state,
                                           int threshold_pct) const noexcept {
  return !state.battery.on_dock_contact && state.battery.soc_pct <= threshold_pct;
}

bool CommonRules::IsOtaAllowed(const core::RobotState& state, int min_soc_pct) const noexcept {
  return state.task.top_state == core::TopState::kStandby &&
         state.battery.on_dock_contact &&
         state.battery.soc_pct >= min_soc_pct &&
         !state.safety.hw_estop_latched;
}

}  // namespace cbot::biz
