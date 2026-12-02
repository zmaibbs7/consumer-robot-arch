#pragma once

#include <cstdint>

namespace hwa {

class TimeSync {
 public:
  void UpdateOffsetUs(std::int64_t soc_us, std::int64_t mcu_us) noexcept;
  std::int64_t AlignMcuToSocUs(std::int64_t mcu_us) const noexcept;

 private:
  std::int64_t offset_us_{0};
};

}  // namespace hwa
