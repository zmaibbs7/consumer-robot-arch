#pragma once

#include <cstdint>

namespace cbot::modules {

enum class RtkFixState : std::uint8_t {
  kInvalid = 0,
  kSingle = 1,
  kFloat = 2,
  kFixed = 3,
};

class RtkModule {
 public:
  void UpdateFixState(RtkFixState state) noexcept { fix_state_ = state; }
  RtkFixState FixState() const noexcept { return fix_state_; }

 private:
  RtkFixState fix_state_{RtkFixState::kInvalid};
};

}  // namespace cbot::modules
