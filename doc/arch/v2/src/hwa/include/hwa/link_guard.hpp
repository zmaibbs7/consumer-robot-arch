#pragma once

#include <cstdint>

namespace hwa {

class LinkGuard {
 public:
  void OnHeartbeat(std::int64_t now_ms) noexcept;
  bool IsLinkHealthy(std::int64_t now_ms, std::int64_t timeout_ms = 1000) const noexcept;
  void SetHwEstopLatched(bool latched) noexcept { hw_estop_latched_ = latched; }
  bool IsHwEstopLatched() const noexcept { return hw_estop_latched_; }

 private:
  std::int64_t last_hb_ms_{0};
  bool has_hb_{false};
  bool hw_estop_latched_{false};
};

}  // namespace hwa
