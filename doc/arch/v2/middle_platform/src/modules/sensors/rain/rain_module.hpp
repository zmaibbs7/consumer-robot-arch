#pragma once

namespace cbot::modules {

class RainModule {
 public:
  void SetRaining(bool raining) noexcept { raining_ = raining; }
  bool IsRaining() const noexcept { return raining_; }

 private:
  bool raining_{false};
};

}  // namespace cbot::modules
