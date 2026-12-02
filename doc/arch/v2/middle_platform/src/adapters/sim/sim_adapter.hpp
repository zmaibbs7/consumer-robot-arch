#pragma once

#include "modules/mcu_domain/mcu_domain.hpp"

namespace cbot::adapters {

// Docker simulation adapter: injects typed samples isomorphic to adapters/hwa,
// bypassing raw MCU byte forging while exercising 100% of modules/mcu_domain.
class SimAdapter {
 public:
  modules::BatterySample MakeSimulatedBattery(std::uint8_t soc_pct, bool on_dock) const;
};

}  // namespace cbot::adapters
