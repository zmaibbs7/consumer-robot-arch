#include "hwa/imu_odom.hpp"

namespace hwa {

void ImuOdomPublisher::SetAlgoSink(std::function<void(const ImuOdomSample&)> sink) {
  sink_ = std::move(sink);
}

void ImuOdomPublisher::Publish(const ImuOdomSample& sample) {
  if (sink_) {
    sink_(sample);
  }
}

}  // namespace hwa
