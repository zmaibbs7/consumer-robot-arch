#include "adapters/sim/sim_adapter.hpp"

namespace cbot::adapters {

modules::BatterySample SimAdapter::MakeSimulatedBattery(std::uint8_t soc_pct, bool on_dock) const {
  modules::BatterySample sample;
  sample.soc_pct = soc_pct;
  sample.on_dock_contact = on_dock;
  sample.is_charging = on_dock && soc_pct < 100;
  return sample;
}

}  // namespace cbot::adapters
