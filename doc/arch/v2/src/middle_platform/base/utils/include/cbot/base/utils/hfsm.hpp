#pragma once

#include <functional>
#include <unordered_map>
#include <utility>

#include "cbot/base/utils/enum_utils.hpp"
#include "cbot/base/utils/log.hpp"

namespace cbot::base {

// Minimal C++17 table/callback-driven top-level FSM (easy to debug, zero template bloat).
template <typename StateEnum>
class SimpleFsm {
 public:
  struct StateHooks {
    std::function<void()> on_enter;
    std::function<void()> on_tick;
    std::function<void()> on_exit;
  };

  explicit SimpleFsm(StateEnum initial) : current_(initial) {}

  void Register(StateEnum state, StateHooks hooks) {
    hooks_[state] = std::move(hooks);
  }

  void Start() {
    if (started_) {
      return;
    }
    started_ = true;
    CBOT_LOG_DEBUG("fsm", "start state={}", EnumName(current_));
    auto it = hooks_.find(current_);
    if (it != hooks_.end() && it->second.on_enter) {
      it->second.on_enter();
    }
  }

  bool TransitionTo(StateEnum next) {
    if (next == current_) {
      return false;
    }
    const StateEnum prev = current_;
    auto prev_it = hooks_.find(prev);
    if (prev_it != hooks_.end() && prev_it->second.on_exit) {
      prev_it->second.on_exit();
    }
    current_ = next;
    CBOT_LOG_DEBUG("fsm", "transition {} -> {}", EnumName(prev), EnumName(current_));
    auto next_it = hooks_.find(current_);
    if (next_it != hooks_.end() && next_it->second.on_enter) {
      next_it->second.on_enter();
    }
    return true;
  }

  void Tick() {
    auto it = hooks_.find(current_);
    if (it != hooks_.end() && it->second.on_tick) {
      it->second.on_tick();
    }
  }

  StateEnum Current() const noexcept { return current_; }

 private:
  StateEnum current_;
  bool started_{false};
  std::unordered_map<StateEnum, StateHooks> hooks_;
};

}  // namespace cbot::base
