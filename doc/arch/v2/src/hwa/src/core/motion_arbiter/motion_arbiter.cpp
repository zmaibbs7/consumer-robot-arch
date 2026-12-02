#include "hwa/motion_arbiter.hpp"

namespace hwa {

void MotionArbiter::OnLeaseUpdate(const ControlLease& lease, std::int64_t now_ms) noexcept {
  active_mode_ = lease.mode;
  lease_expire_ms_ = (lease.mode == ControlMode::kIdle)
                         ? now_ms
                         : (now_ms + static_cast<std::int64_t>(lease.ttl_ms));
  if (active_mode_ == ControlMode::kIdle) {
    has_cmd_ = false;
  }
}

void MotionArbiter::OnVelocityCmd(const VelocityCmd& cmd, std::int64_t now_ms) noexcept {
  if (!IsLeaseActive(now_ms)) {
    return;
  }
  const bool match_nav =
      (active_mode_ == ControlMode::kNavCtrl && cmd.source == VelocitySource::kAlgorithmNav);
  const bool match_mid =
      (active_mode_ == ControlMode::kMidCtrl && cmd.source == VelocitySource::kMiddlePlatform);
  if (match_nav || match_mid) {
    last_accepted_cmd_ = cmd;
    has_cmd_ = true;
  }
}

bool MotionArbiter::IsLeaseActive(std::int64_t now_ms) const noexcept {
  return active_mode_ != ControlMode::kIdle && now_ms < lease_expire_ms_;
}

ArbitratedVelocity MotionArbiter::Evaluate(std::int64_t now_ms) noexcept {
  if (!IsLeaseActive(now_ms)) {
    // Lease expired or mode is IDLE -> fail-safe zero-velocity stop!
    active_mode_ = ControlMode::kIdle;
    has_cmd_ = false;
    return ArbitratedVelocity{true, 0.0, 0.0};
  }
  if (!has_cmd_) {
    return ArbitratedVelocity{true, 0.0, 0.0};
  }
  return ArbitratedVelocity{false, last_accepted_cmd_.linear_mps, last_accepted_cmd_.angular_rps};
}

}  // namespace hwa
