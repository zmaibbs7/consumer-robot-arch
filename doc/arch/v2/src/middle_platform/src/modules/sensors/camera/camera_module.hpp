#pragma once

namespace cbot::modules {

class CameraModule {
 public:
  void SetPowered(bool on) noexcept { powered_ = on; }
  bool IsPowered() const noexcept { return powered_; }

 private:
  bool powered_{false};
};

}  // namespace cbot::modules
