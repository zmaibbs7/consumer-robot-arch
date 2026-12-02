#include <iostream>
#include <string>

#include "hwa/hwa_ipc.hpp"
#include "hwa/imu_odom.hpp"
#include "hwa/link_guard.hpp"
#include "hwa/mcu_passthrough.hpp"
#include "hwa/motion_arbiter.hpp"
#include "hwa/time_sync.hpp"
#include "hwa/transport.hpp"

#if defined(HWA_ENABLE_ROS2)
#include <rclcpp/rclcpp.hpp>
#endif

int main(int argc, char** argv) {
  std::string mode = "mock";
  for (int i = 1; i + 1 < argc; ++i) {
    if (std::string(argv[i]) == "--mode") {
      mode = argv[i + 1];
    }
  }

  auto transport = (mode == "real") ? hwa::CreateUartUsbTransport()
                                    : hwa::CreateRos2MockTransport();
  transport->Open(mode == "real" ? "/dev/ttyUSB0" : "/sim/mcu_mock");

  hwa::HwaIpc ipc;
  hwa::McuPassthrough passthrough;
  hwa::ImuOdomPublisher imu_odom;
  hwa::MotionArbiter arbiter;
  hwa::TimeSync time_sync;
  hwa::LinkGuard link_guard;

  passthrough.SetToMiddlePlatformSink([&](const hwa::McuFrame& f) {
    ipc.PublishPassthroughToMid(f);
  });
  passthrough.SetToMcuSink([&](const hwa::McuFrame& f) { transport->SendFrame(f); });
  transport->SetRxCallback([&](const hwa::McuFrame& f) { passthrough.ForwardFromMcu(f); });
  imu_odom.SetAlgoSink([&](const hwa::ImuOdomSample& s) { ipc.PublishImuOdomToAlgo(s); });

#if defined(HWA_ENABLE_ROS2)
  rclcpp::init(argc, argv);
  auto node = std::make_shared<rclcpp::Node>("hwa_node");
  std::cout << "[INFO] [hwa:app] hwa_node started with ROS 2 (transport=" << transport->Name() << ")\n";
  rclcpp::spin(node);
  rclcpp::shutdown();
#else
  // Standalone zero-dependency smoke run.
  time_sync.UpdateOffsetUs(1000000, 500000);
  link_guard.OnHeartbeat(100);
  passthrough.ForwardFromMiddlePlatform(hwa::McuFrame{0x0101, {85, 0x01}, 0});
  imu_odom.Publish(hwa::ImuOdomSample{time_sync.AlignMcuToSocUs(500100), 0.3, 0.0, 0.0});

  arbiter.OnLeaseUpdate({hwa::ControlMode::kNavCtrl, 1, 300}, 100);
  arbiter.OnVelocityCmd({hwa::VelocitySource::kAlgorithmNav, 0.5, 0.1}, 120);
  const auto active_v = arbiter.Evaluate(200);
  const auto expired_v = arbiter.Evaluate(450);  // > 100 + 300ms -> fail-safe stop!

  std::cout << "[INFO] [hwa:app] transport=" << transport->Name()
            << " link_healthy=" << (link_guard.IsLinkHealthy(200) ? "true" : "false")
            << " active_v=" << active_v.linear_mps
            << " expired_stop=" << (expired_v.should_stop ? "true" : "false") << "\n";
#endif

  transport->Close();
  return 0;
}
