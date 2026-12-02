#pragma once

#include <cstdint>
#include <vector>

#include "cbot/core/engine/brain_engine.hpp"

namespace cbot::adapters {

// BLE adapter: binary frame unpack, near-field commands, and teleop fast-path entry.
class BleAdapter {
 public:
  bool ParseFrame(const std::vector<std::uint8_t>& frame, core::UserCommand& out_cmd) const;
};

}  // namespace cbot::adapters
