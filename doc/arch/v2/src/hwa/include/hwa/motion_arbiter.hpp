#pragma once

#include <cstdint>

#include "hwa/types.hpp"

namespace hwa {

struct ArbitratedVelocity {
  bool should_stop{true};
  double linear_mps{0.0};
  double angular_rps{0.0};
};

// Manages IDLE / MID_CTRL / NAV_CTRL and enforces middle-platform TTL lease (default 300ms).
// Allows algorithm nav direct cmd_vel in NAV_CTRL; automatically drops to IDLE and commands
// zero-velocity stop if middle-platform crashes or misses lease renewal.
class MotionArbiter {
 public:
  void OnLeaseUpdate(const ControlLease& lease, std::int64_t now_ms) noexcept;
  void OnVelocityCmd(const VelocityCmd& cmd, std::int64_t now_ms) noexcept;
  ArbitratedVelocity Evaluate(std::int64_t now_ms) noexcept;

  ControlMode ActiveMode() const noexcept { return active_mode_; }
  bool IsLeaseActive(std::int64_t now_ms) const noexcept;

 private:
  ControlMode active_mode_{ControlMode::kIdle};
  std::int64_t lease_expire_ms_{0};
  VelocityCmd last_accepted_cmd_{};
  bool has_cmd_{false};
};

}  // namespace hwa
