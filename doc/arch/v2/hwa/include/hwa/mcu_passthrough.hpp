#pragma once

#include <functional>

#include "hwa/types.hpp"

namespace hwa {

// Transparent forwarding for volatile per-SKU MCU frames (screen/button/battery/LED/rain).
class McuPassthrough {
 public:
  void SetToMiddlePlatformSink(std::function<void(const McuFrame&)> sink);
  void SetToMcuSink(std::function<void(const McuFrame&)> sink);

  void ForwardFromMcu(const McuFrame& frame);
  void ForwardFromMiddlePlatform(const McuFrame& frame);

 private:
  std::function<void(const McuFrame&)> to_mid_;
  std::function<void(const McuFrame&)> to_mcu_;
};

}  // namespace hwa
