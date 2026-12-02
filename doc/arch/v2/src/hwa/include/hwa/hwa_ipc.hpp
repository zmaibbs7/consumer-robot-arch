#pragma once

#include "hwa/types.hpp"

namespace hwa {

// Upper ROS 2 communication facade (compiles with rclcpp when HWA_ENABLE_ROS2=1,
// or lightweight console stub in standalone builds).
class HwaIpc {
 public:
  void PublishPassthroughToMid(const McuFrame& frame);
  void PublishImuOdomToAlgo(const ImuOdomSample& sample);
};

}  // namespace hwa
