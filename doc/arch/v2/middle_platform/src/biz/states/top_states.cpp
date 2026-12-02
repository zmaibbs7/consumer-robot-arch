#include "biz/states/top_states.hpp"

#include "cbot/base/utils/log.hpp"

namespace cbot::biz {

TopStateController::TopStateController() : fsm_(core::TopState::kStandby) {
  fsm_.Register(core::TopState::kStandby,
                {[]() { CBOT_LOG_INFO("biz.state", "enter Standby"); }, nullptr, nullptr});
  fsm_.Register(core::TopState::kWorking,
                {[]() { CBOT_LOG_INFO("biz.state", "enter Working"); }, nullptr, nullptr});
  fsm_.Register(core::TopState::kPairNet,
                {[]() { CBOT_LOG_INFO("biz.state", "enter BLE PairNet"); }, nullptr, nullptr});
  fsm_.Register(core::TopState::kEmergencyStop,
                {[]() { CBOT_LOG_WARN("biz.state", "enter EmergencyStop"); }, nullptr, nullptr});
  fsm_.Start();
}

void TopStateController::SyncTo(core::TopState state) {
  fsm_.TransitionTo(state);
}

void TopStateController::Tick() {
  fsm_.Tick();
}

}  // namespace cbot::biz
