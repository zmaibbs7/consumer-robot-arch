#include "hwa/hwa_ipc.hpp"

#include <iostream>

namespace hwa {

void HwaIpc::PublishPassthroughToMid(const McuFrame& frame) {
  std::cout << "[INFO] [hwa:ipc] passthrough -> mid msg_id=0x" << std::hex << frame.msg_id
            << std::dec << " len=" << frame.payload.size() << "\n";
}

void HwaIpc::PublishImuOdomToAlgo(const ImuOdomSample& sample) {
  std::cout << "[INFO] [hwa:ipc] imu_odom -> algo vx=" << sample.vx_mps
            << " wz=" << sample.wz_rps << "\n";
}

}  // namespace hwa
