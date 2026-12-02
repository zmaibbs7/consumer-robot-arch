#include <chrono>
#include <memory>
#include <string>

#include <ament_index_cpp/get_package_share_directory.hpp>
#include <cbot_msgs/msg/control_lease.hpp>
#include <cbot_msgs/msg/mcu_raw_frame.hpp>
#include <cbot_msgs/msg/robot_status.hpp>
#include <rclcpp/rclcpp.hpp>

#include "adapters/algo/algo_adapter.hpp"
#include "adapters/ble/ble_adapter.hpp"
#include "adapters/hwa/hwa_adapter.hpp"
#include "adapters/iot/iot_adapter.hpp"
#include "adapters/net_os/net_os_adapter.hpp"
#include "adapters/ota_base/ota_base_adapter.hpp"
#include "adapters/sim/sim_adapter.hpp"
#include "biz/actions/action_registry.hpp"
#include "biz/common/common_rules.hpp"
#include "biz/mower/anti_theft.hpp"
#include "biz/states/top_states.hpp"
#include "cbot/base/runtime/config_loader.hpp"
#include "cbot/base/runtime/thread_pool.hpp"
#include "cbot/base/utils/clock.hpp"
#include "cbot/base/utils/log.hpp"
#include "cbot/base/utils/workflow.hpp"
#include "cbot/core/engine/brain_engine.hpp"
#include "modules/mcu_domain/mcu_domain.hpp"
#include "modules/sensors/gnss/gnss_module.hpp"
#include "services/cloud_sync/cloud_sync_service.hpp"
#include "services/connectivity/connectivity_service.hpp"
#include "services/hmi/hmi_service.hpp"
#include "services/map/map_service.hpp"

namespace {

// Bridges ROS 2 node->now() into IClock so core/biz get use_sim_time for free.
class RosClockAdapter final : public cbot::base::IClock {
 public:
  explicit RosClockAdapter(rclcpp::Node& node) : node_(node) {}
  std::int64_t NowMs() const noexcept override {
    return node_.now().nanoseconds() / 1000000;
  }

 private:
  rclcpp::Node& node_;
};

}  // namespace

class MiddlePlatformNode : public rclcpp::Node {
 public:
  MiddlePlatformNode()
      : rclcpp::Node("middle_platform_node"),
        clock_(*this),
        bg_pool_(2),
        cloud_sync_(bg_pool_) {
    const std::string default_cfg_dir =
        ament_index_cpp::get_package_share_directory("middle_platform") + "/configs";
    const std::string config_dir =
        this->declare_parameter<std::string>("config_dir", default_cfg_dir);
    const std::string product_file =
        this->declare_parameter<std::string>("product_yaml", "mower_demo.yaml");

    auto product_res = cbot::base::ConfigLoader::LoadProductYaml(
        config_dir + "/products/" + product_file);
    if (!product_res) {
      throw std::runtime_error("Failed to load product YAML: " + product_res.message());
    }
    product_ = product_res.value();
    CBOT_LOG_INFO("app", "Loaded SKU=" << product_.sku_id << " category=" << product_.category
                                       << " low_bat=" << product_.low_battery_dock_pct
                                       << "% lease_ttl=" << product_.lease_ttl_ms << "ms");

    engine_ = std::make_unique<cbot::core::BrainEngine>(clock_, product_.lease_ttl_ms);

    auto wf_res = cbot::base::ConfigLoader::LoadWorkflowYaml(
        config_dir + "/workflows/" + product_.default_workflow);
    if (!wf_res) {
      throw std::runtime_error("Failed to load workflow YAML: " + wf_res.message());
    }
    cbot::biz::RegisterDemoActions(wf_runner_, *engine_);
    auto load_res = wf_runner_.Load(wf_res.value());
    if (!load_res) {
      throw std::runtime_error("Workflow validation failed: " + load_res.message());
    }
    engine_->SetWorkflowRunner(&wf_runner_);

    // ROS 2 2-group concurrency model:
    // 1) main_group_: unique main thread (20ms tick + control-plane callbacks)
    // 2) query_group_: separate thread for heavy JSON parsing & read-only GET queries
    main_group_ = this->create_callback_group(rclcpp::CallbackGroupType::MutuallyExclusive);
    query_group_ = this->create_callback_group(rclcpp::CallbackGroupType::MutuallyExclusive);

    lease_pub_ = this->create_publisher<cbot_msgs::msg::ControlLease>("/cbot/control_lease", 10);
    status_pub_ = this->create_publisher<cbot_msgs::msg::RobotStatus>("/cbot/robot_status", 10);

    rclcpp::SubscriptionOptions main_sub_opts;
    main_sub_opts.callback_group = main_group_;
    mcu_rx_sub_ = this->create_subscription<cbot_msgs::msg::McuRawFrame>(
        "/hwa/mcu_rx", 20,
        [this](const cbot_msgs::msg::McuRawFrame::SharedPtr msg) {
          cbot::modules::BatterySample sample;
          if (hwa_adapter_.DecodeBatteryFrame(msg->msg_id, msg->payload, sample)) {
            mcu_domain_.OnBatterySample(sample, engine_->MutableState());
          }
        },
        main_sub_opts);

    engine_->SetIntentFlusher([this](const std::vector<cbot::core::OutputIntent>& intents) {
      for (const auto& intent : intents) {
        if (intent.kind == cbot::core::IntentKind::kSendControlLease) {
          cbot_msgs::msg::ControlLease msg;
          msg.header.stamp = this->now();
          msg.mode = static_cast<std::uint8_t>(intent.control_mode);
          msg.lease_seq = intent.lease_seq;
          msg.ttl_ms = intent.ttl_ms;
          lease_pub_->publish(msg);
        } else {
          hwa_adapter_.SendIntent(intent);
          algo_adapter_.SendIntent(intent);
        }
      }
    });

    // 20ms (50Hz) deterministic main tick.
    main_timer_ = this->create_wall_timer(
        std::chrono::milliseconds(20),
        [this]() {
          for (const auto& done : bg_pool_.DrainCompleted()) {
            CBOT_LOG_INFO("app", "bg done: " << done.task_tag << " -> " << done.detail);
          }
          engine_->TickOnce();
          top_states_.SyncTo(engine_->State().task.top_state);

          // Publish lightweight status summary at 5Hz (every 10 ticks).
          if (engine_->State().task.tick_count % 10 == 0) {
            auto snap = engine_->Mirror().Snapshot();
            cbot_msgs::msg::RobotStatus st;
            st.header.stamp = this->now();
            st.top_state = cbot::core::TopStateName(snap->task.top_state);
            st.battery_soc = snap->battery.soc_pct;
            st.on_dock = snap->battery.on_dock_contact;
            st.safety_latched = snap->safety.hw_estop_latched;
            st.active_fault_mask = snap->safety.active_fault_mask;
            status_pub_->publish(st);
          }
        },
        main_group_);

    CBOT_LOG_INFO("app", "middle_platform_node initialized (engine=" << wf_runner_.EngineName()
                                                                    << ")");
  }

 private:
  RosClockAdapter clock_;
  cbot::base::ProductConfig product_;
  std::unique_ptr<cbot::core::BrainEngine> engine_;
  cbot::base::SimpleYamlWorkflowRunner wf_runner_;
  cbot::modules::McuDomainModule mcu_domain_;
  cbot::modules::GnssModule gnss_mod_;
  cbot::adapters::HwaAdapter hwa_adapter_;
  cbot::adapters::AlgoAdapter algo_adapter_;
  cbot::biz::TopStateController top_states_;
  cbot::services::ConnectivityService connectivity_svc_;
  cbot::services::MapService map_svc_;
  cbot::services::HmiService hmi_svc_;
  cbot::base::BackgroundPool bg_pool_;
  cbot::services::CloudSyncService cloud_sync_;

  rclcpp::CallbackGroup::SharedPtr main_group_;
  rclcpp::CallbackGroup::SharedPtr query_group_;
  rclcpp::Publisher<cbot_msgs::msg::ControlLease>::SharedPtr lease_pub_;
  rclcpp::Publisher<cbot_msgs::msg::RobotStatus>::SharedPtr status_pub_;
  rclcpp::Subscription<cbot_msgs::msg::McuRawFrame>::SharedPtr mcu_rx_sub_;
  rclcpp::TimerBase::SharedPtr main_timer_;
};

int main(int argc, char** argv) {
  cbot::base::Logger::Init("middle_platform");
  rclcpp::init(argc, argv);

  auto node = std::make_shared<MiddlePlatformNode>();
  rclcpp::executors::MultiThreadedExecutor exec(rclcpp::ExecutorOptions{}, 2);
  exec.add_node(node);
  exec.spin();

  rclcpp::shutdown();
  return 0;
}
