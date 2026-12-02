#pragma once

#include <cstdint>

#include "cbot/core/state/robot_state.hpp"

namespace cbot::modules {

// Standardized typed samples produced by adapters/hwa (Codec) or adapters/sim (Docker).
// modules/ NEVER touches raw UART/MCU byte streams.
struct BatterySample {
  std::uint8_t soc_pct{100};
  bool on_dock_contact{true};
  bool is_charging{false};
  int temp_deci_c{250};
};

struct SafetyIoSample {
  bool hw_estop_latched{false};
  bool lifted{false};
};

class McuDomainModule {
 public:
  void OnBatterySample(const BatterySample& sample, core::RobotState& state);
  void OnSafetyIoSample(const SafetyIoSample& sample, core::RobotState& state);
};

}  // namespace cbot::modules
