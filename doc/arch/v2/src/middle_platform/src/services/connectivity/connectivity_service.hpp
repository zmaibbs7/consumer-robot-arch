#pragma once

#include "cbot/core/state/robot_state.hpp"

namespace cbot::services {

enum class ActiveUplink {
  kNone = 0,
  kBle = 1,
  kWifi = 2,
  kLte4G = 3,
};

// Manages Wi-Fi/4G failover, 4G heartbeat/upload throttling, and BLE<->IoT channel fallback.
class ConnectivityService {
 public:
  ActiveUplink SelectUplink(const core::ConnectivitySlice& net) const noexcept;
  int HeartbeatIntervalSec(ActiveUplink link) const noexcept;
};

}  // namespace cbot::services
