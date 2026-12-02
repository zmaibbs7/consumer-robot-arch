#pragma once

#include "cbot/core/state/robot_state.hpp"

namespace cbot::services {

enum class LedPattern {
  kGreenSolid = 0,
  kGreenBreathing = 1,
  kBlueBlink = 2,
  kRedFlash = 3,
};

// Read-only state-driven HMI view service (screen / LED / voice priority).
// Never mutates RobotState; workflows never fight over LED/screen directly.
class HmiService {
 public:
  LedPattern ResolveLed(const core::RobotState& state) const noexcept;
};

}  // namespace cbot::services
