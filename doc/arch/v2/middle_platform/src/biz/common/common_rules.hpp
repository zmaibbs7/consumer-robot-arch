#pragma once

#include "cbot/core/state/robot_state.hpp"

namespace cbot::biz {

// Cross-category shared rules (schedule / DND / low-battery docking / OTA admission).
class CommonRules {
 public:
  bool ShouldAutoDockForBattery(const core::RobotState& state, int threshold_pct) const noexcept;
  bool IsOtaAllowed(const core::RobotState& state, int min_soc_pct = 35) const noexcept;
};

}  // namespace cbot::biz
