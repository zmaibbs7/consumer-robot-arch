#include "hwa/time_sync.hpp"

namespace hwa {

void TimeSync::UpdateOffsetUs(std::int64_t soc_us, std::int64_t mcu_us) noexcept {
  offset_us_ = soc_us - mcu_us;
}

std::int64_t TimeSync::AlignMcuToSocUs(std::int64_t mcu_us) const noexcept {
  return mcu_us + offset_us_;
}

}  // namespace hwa
