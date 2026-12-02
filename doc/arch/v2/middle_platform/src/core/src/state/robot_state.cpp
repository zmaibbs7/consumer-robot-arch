#include "cbot/core/state/robot_state.hpp"

namespace cbot::core {

StateMirror::StateMirror() : current_(std::make_shared<RobotState>()) {}

void StateMirror::Publish(const RobotState& state) {
  auto next = std::make_shared<const RobotState>(state);
  std::lock_guard<std::mutex> lock(mu_);
  current_ = std::move(next);
}

std::shared_ptr<const RobotState> StateMirror::Snapshot() const {
  std::lock_guard<std::mutex> lock(mu_);
  return current_;
}

}  // namespace cbot::core
