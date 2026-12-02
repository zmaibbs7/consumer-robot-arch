#pragma once

#include <cstdint>
#include <vector>

#include "cbot/core/engine/brain_engine.hpp"
#include "modules/mcu_domain/mcu_domain.hpp"

namespace cbot::adapters {

// Boundary adapter for HWA ROS 2 topics + volatile MCU passthrough binary Codec.
// Raw byte decoding stops here; modules/ only sees typed samples.
class HwaAdapter {
 public:
  bool DecodeBatteryFrame(std::uint16_t msg_id,
                          const std::vector<std::uint8_t>& payload,
                          modules::BatterySample& out) const;
  void SendIntent(const core::OutputIntent& intent);
};

}  // namespace cbot::adapters
