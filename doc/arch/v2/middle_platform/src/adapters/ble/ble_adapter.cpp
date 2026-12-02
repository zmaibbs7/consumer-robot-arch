#include "adapters/ble/ble_adapter.hpp"

namespace cbot::adapters {

bool BleAdapter::ParseFrame(const std::vector<std::uint8_t>& frame,
                            core::UserCommand& out_cmd) const {
  if (frame.empty()) {
    return false;
  }
  out_cmd.priority = core::CommandPriority::kP4RemoteUser;
  out_cmd.kind = (frame[0] == 1) ? core::CommandKind::kStartWork : core::CommandKind::kStopWork;
  return true;
}

}  // namespace cbot::adapters
