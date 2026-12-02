#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>

namespace cbot::core {

enum class TopState : std::uint8_t {
  kStandby = 0,
  kWorking = 1,
  kPairNet = 2,
  kReturning = 3,
  kEmergencyStop = 4,
  kFault = 5,
};

inline const char* TopStateName(TopState s) noexcept {
  switch (s) {
    case TopState::kStandby:       return "Standby";
    case TopState::kWorking:       return "Working";
    case TopState::kPairNet:       return "PairNet";
    case TopState::kReturning:     return "Returning";
    case TopState::kEmergencyStop: return "EmergencyStop";
    case TopState::kFault:         return "Fault";
  }
  return "Unknown";
}

enum class MotionControlMode : std::uint8_t {
  kIdle = 0,
  kMidCtrl = 1,
  kNavCtrl = 2,
};

struct BatterySlice {
  std::uint8_t soc_pct{100};
  bool on_dock_contact{true};
  bool is_charging{false};
  int temp_deci_c{250};
};

struct SafetySlice {
  bool hw_estop_latched{false};
  bool lifted{false};
  bool child_lock{false};
  std::uint32_t active_fault_mask{0};
};

struct GnssSlice {
  bool valid{false};
  int satellites{0};
  double lat_deg{0.0};
  double lon_deg{0.0};
};

struct ConnectivitySlice {
  bool ble_connected{false};
  bool wifi_connected{false};
  bool lte_connected{false};
  int lte_rssi{0};
};

struct TaskSlice {
  TopState top_state{TopState::kStandby};
  MotionControlMode control_mode{MotionControlMode::kIdle};
  std::uint32_t lease_seq{0};
  std::uint64_t tick_count{0};
};

// Single Source of Truth (SSOT) owned exclusively by main_ros_thread.
struct RobotState {
  BatterySlice battery;
  SafetySlice safety;
  GnssSlice gnss;
  ConnectivitySlice connectivity;
  TaskSlice task;
};

// Immutable read-only mirror published at the end of each tick.
// Consumed lock-free/safely by query_parse_thread (GET) and services/hmi.
class StateMirror {
 public:
  StateMirror();

  void Publish(const RobotState& state);
  std::shared_ptr<const RobotState> Snapshot() const;

 private:
  mutable std::mutex mu_;
  std::shared_ptr<const RobotState> current_;
};

}  // namespace cbot::core
