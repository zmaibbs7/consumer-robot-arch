#include "hwa/link_guard.hpp"

namespace hwa {

void LinkGuard::OnHeartbeat(std::int64_t now_ms) noexcept {
  last_hb_ms_ = now_ms;
  has_hb_ = true;
}

bool LinkGuard::IsLinkHealthy(std::int64_t now_ms, std::int64_t timeout_ms) const noexcept {
  return has_hb_ && (now_ms - last_hb_ms_) <= timeout_ms;
}

}  // namespace hwa
