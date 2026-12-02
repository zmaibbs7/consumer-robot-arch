#pragma once

#include <cstdint>
#include <vector>

namespace hwa {

struct McuFrame {
  std::uint16_t msg_id{0};
  std::vector<std::uint8_t> payload;
  std::int64_t hw_timestamp_us{0};
};

enum class ControlMode : std::uint8_t {
  kIdle = 0,
  kMidCtrl = 1,
  kNavCtrl = 2,
};

enum class VelocitySource : std::uint8_t {
  kMiddlePlatform = 1,
  kAlgorithmNav = 2,
};

struct ControlLease {
  ControlMode mode{ControlMode::kIdle};
  std::uint32_t lease_seq{0};
  std::uint32_t ttl_ms{300};
};

struct VelocityCmd {
  VelocitySource source{VelocitySource::kAlgorithmNav};
  double linear_mps{0.0};
  double angular_rps{0.0};
};

struct ImuOdomSample {
  std::int64_t timestamp_us{0};
  double vx_mps{0.0};
  double wz_rps{0.0};
  double yaw_rad{0.0};
};

}  // namespace hwa
