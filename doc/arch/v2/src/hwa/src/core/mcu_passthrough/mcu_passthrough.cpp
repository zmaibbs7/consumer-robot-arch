#include "hwa/mcu_passthrough.hpp"

namespace hwa {

void McuPassthrough::SetToMiddlePlatformSink(std::function<void(const McuFrame&)> sink) {
  to_mid_ = std::move(sink);
}

void McuPassthrough::SetToMcuSink(std::function<void(const McuFrame&)> sink) {
  to_mcu_ = std::move(sink);
}

void McuPassthrough::ForwardFromMcu(const McuFrame& frame) {
  if (to_mid_) {
    to_mid_(frame);
  }
}

void McuPassthrough::ForwardFromMiddlePlatform(const McuFrame& frame) {
  if (to_mcu_) {
    to_mcu_(frame);
  }
}

}  // namespace hwa
