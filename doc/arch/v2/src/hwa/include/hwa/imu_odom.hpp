#pragma once

#include <functional>

#include "hwa/types.hpp"

namespace hwa {

// Direct high-frequency IMU & wheel odometry publisher to algorithm processes.
class ImuOdomPublisher {
 public:
  void SetAlgoSink(std::function<void(const ImuOdomSample&)> sink);
  void Publish(const ImuOdomSample& sample);

 private:
  std::function<void(const ImuOdomSample&)> sink_;
};

}  // namespace hwa
