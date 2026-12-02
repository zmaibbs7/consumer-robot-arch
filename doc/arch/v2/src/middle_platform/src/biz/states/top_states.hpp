#pragma once

#include "cbot/base/utils/hfsm.hpp"
#include "cbot/core/state/robot_state.hpp"

namespace cbot::biz {

// Top-level state machine skeleton (Standby / Working / PairNet / EmergencyStop).
class TopStateController {
 public:
  TopStateController();

  void SyncTo(core::TopState state);
  void Tick();
  core::TopState Current() const noexcept { return fsm_.Current(); }

 private:
  base::SimpleFsm<core::TopState> fsm_;
};

}  // namespace cbot::biz
