#include "modules/mcu_domain/mcu_domain.hpp"

namespace cbot::modules {

void McuDomainModule::OnBatterySample(const BatterySample& sample, core::RobotState& state) {
  state.battery.soc_pct = sample.soc_pct;
  state.battery.on_dock_contact = sample.on_dock_contact;
  state.battery.is_charging = sample.is_charging;
  state.battery.temp_deci_c = sample.temp_deci_c;
}

void McuDomainModule::OnSafetyIoSample(const SafetyIoSample& sample, core::RobotState& state) {
  state.safety.hw_estop_latched = sample.hw_estop_latched;
  state.safety.lifted = sample.lifted;
}

}  // namespace cbot::modules
