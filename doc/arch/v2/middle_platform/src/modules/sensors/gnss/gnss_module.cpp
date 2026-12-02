#include "modules/sensors/gnss/gnss_module.hpp"

namespace cbot::modules {

void GnssModule::OnSample(const RawGnssSample& sample, core::RobotState& state) {
  // Filter weak satellite fixes before updating SSOT.
  const bool reliable = (sample.fix_quality > 2 && sample.satellites > 3);
  state.gnss.valid = reliable;
  state.gnss.satellites = sample.satellites;
  if (reliable) {
    state.gnss.lat_deg = sample.lat_deg;
    state.gnss.lon_deg = sample.lon_deg;
  }
}

}  // namespace cbot::modules
