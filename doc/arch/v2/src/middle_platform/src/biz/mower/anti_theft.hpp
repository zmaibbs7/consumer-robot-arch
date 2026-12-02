#pragma once

#include "cbot/core/state/robot_state.hpp"

namespace cbot::biz::mower {

// Mower-specific domain extension: GNSS geofence anti-theft skeleton.
class AntiTheftGuard {
 public:
  void SetDockAnchor(double lat_deg, double lon_deg) noexcept;
  bool IsOutsideFence(const core::RobotState& state) const noexcept;

 private:
  bool has_anchor_{false};
  double anchor_lat_{0.0};
  double anchor_lon_{0.0};
};

}  // namespace cbot::biz::mower
