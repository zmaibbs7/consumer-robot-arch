#include "biz/mower/anti_theft.hpp"

#include <cmath>

namespace cbot::biz::mower {

void AntiTheftGuard::SetDockAnchor(double lat_deg, double lon_deg) noexcept {
  has_anchor_ = true;
  anchor_lat_ = lat_deg;
  anchor_lon_ = lon_deg;
}

bool AntiTheftGuard::IsOutsideFence(const core::RobotState& state) const noexcept {
  if (!has_anchor_ || !state.gnss.valid || state.battery.on_dock_contact) {
    return false;
  }
  // Rough ~100m threshold placeholder (~0.001 deg). Replaced by Haversine in business impl.
  const double dlat = std::fabs(state.gnss.lat_deg - anchor_lat_);
  const double dlon = std::fabs(state.gnss.lon_deg - anchor_lon_);
  return (dlat > 0.001 || dlon > 0.001);
}

}  // namespace cbot::biz::mower
