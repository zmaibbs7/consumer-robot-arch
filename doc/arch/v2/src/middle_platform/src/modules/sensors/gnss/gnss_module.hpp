#pragma once

#include "cbot/core/state/robot_state.hpp"

namespace cbot::modules {

// Unified GNSS sample shielding 4G-GPS (/hwa/gnss_location) vs RTK (/rtk_location).
struct RawGnssSample {
  int fix_quality{0};
  int satellites{0};
  double lat_deg{0.0};
  double lon_deg{0.0};
};

class GnssModule {
 public:
  void OnSample(const RawGnssSample& sample, core::RobotState& state);
};

}  // namespace cbot::modules
