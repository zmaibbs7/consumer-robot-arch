#include <chrono>
#include <cstdint>
#include <memory>
#include <string>

#include <cbot_msgs/msg/control_lease.hpp>
#include <cbot_msgs/msg/mcu_raw_frame.hpp>
#include <geometry_msgs/msg/twist.hpp>
#include <rclcpp/rclcpp.hpp>

#include "hwa/imu_odom.hpp"
#include "hwa/link_guard.hpp"
#include "hwa/mcu_passthrough.hpp"
#include "hwa/motion_arbiter.hpp"
#include "hwa/time_sync.hpp"
#include "hwa/transport.hpp"

class HwaNode : public rclcpp::Node {
 public:
  HwaNode() : rclcpp::Node("hwa_node") {
    const std::string mode = this->declare_parameter<std::string>("mode", "mock");
    transport_ = (mode == "real") ? hwa::CreateUartUsbTransport()
                                  : hwa::CreateRos2MockTransport();
    transport_->Open(mode == "real" ? "/dev/ttyUSB0" : "/sim/mcu_mock");

    mcu_rx_pub_ = this->create_publisher<cbot_msgs::msg::McuRawFrame>("/hwa/mcu_rx", 20);

    mcu_tx_sub_ = this->create_subscription<cbot_msgs::msg::McuRawFrame>(
        "/hwa/mcu_tx", 20, [this](const cbot_msgs::msg::McuRawFrame::SharedPtr msg) {
          hwa::McuFrame frame;
          frame.msg_id = msg->msg_id;
          frame.payload = msg->payload;
          passthrough_.ForwardFromMiddlePlatform(frame);
        });

    lease_sub_ = this->create_subscription<cbot_msgs::msg::ControlLease>(
        "/cbot/control_lease", 10, [this](const cbot_msgs::msg::ControlLease::SharedPtr msg) {
          hwa::ControlLease lease;
          lease.mode = static_cast<hwa::ControlMode>(msg->mode);
          lease.lease_seq = msg->lease_seq;
          lease.ttl_ms = msg->ttl_ms;
          arbiter_.OnLeaseUpdate(lease, NowMs());
        });

    cmd_vel_sub_ = this->create_subscription<geometry_msgs::msg::Twist>(
        "/cmd_vel", 10, [this](const geometry_msgs::msg::Twist::SharedPtr msg) {
          hwa::VelocityCmd cmd;
          cmd.source = hwa::VelocitySource::kAlgorithmNav;
          cmd.linear_mps = msg->linear.x;
          cmd.angular_rps = msg->angular.z;
          arbiter_.OnVelocityCmd(cmd, NowMs());
        });

    passthrough_.SetToMiddlePlatformSink([this](const hwa::McuFrame& frame) {
      cbot_msgs::msg::McuRawFrame out;
      out.header.stamp = this->now();
      out.msg_id = frame.msg_id;
      out.payload = frame.payload;
      mcu_rx_pub_->publish(out);
    });
    passthrough_.SetToMcuSink([this](const hwa::McuFrame& frame) {
      transport_->SendFrame(frame);
    });
    transport_->SetRxCallback([this](const hwa::McuFrame& frame) {
      passthrough_.ForwardFromMcu(frame);
    });

    // 50Hz motion arbiter & mock telemetry loop.
    guard_timer_ = this->create_wall_timer(std::chrono::milliseconds(20), [this]() {
      const auto now_ms = NowMs();
      link_guard_.OnHeartbeat(now_ms);
      const auto vel = arbiter_.Evaluate(now_ms);
      (void)vel;
      if (++tick_count_ % 25 == 0) {
        // Emit periodic demo battery passthrough frame (msg_id=0x0101, soc=85%, on_dock=1).
        passthrough_.ForwardFromMcu(hwa::McuFrame{0x0101, {85, 0x01}, now_ms * 1000});
      }
    });

    RCLCPP_INFO(this->get_logger(), "hwa_node started (transport=%s)", transport_->Name());
  }

  ~HwaNode() override {
    if (transport_) {
      transport_->Close();
    }
  }

 private:
  std::int64_t NowMs() const {
    return this->now().nanoseconds() / 1000000;
  }

  std::unique_ptr<hwa::ITransport> transport_;
  hwa::McuPassthrough passthrough_;
  hwa::ImuOdomPublisher imu_odom_;
  hwa::MotionArbiter arbiter_;
  hwa::TimeSync time_sync_;
  hwa::LinkGuard link_guard_;
  std::uint64_t tick_count_{0};

  rclcpp::Publisher<cbot_msgs::msg::McuRawFrame>::SharedPtr mcu_rx_pub_;
  rclcpp::Subscription<cbot_msgs::msg::McuRawFrame>::SharedPtr mcu_tx_sub_;
  rclcpp::Subscription<cbot_msgs::msg::ControlLease>::SharedPtr lease_sub_;
  rclcpp::Subscription<geometry_msgs::msg::Twist>::SharedPtr cmd_vel_sub_;
  rclcpp::TimerBase::SharedPtr guard_timer_;
};

int main(int argc, char** argv) {
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<HwaNode>());
  rclcpp::shutdown();
  return 0;
}
