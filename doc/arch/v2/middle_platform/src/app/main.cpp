#include <chrono>
#include <iostream>
#include <string>
#include <thread>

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

#if defined(CBOT_ENABLE_ROS2)
#include <rclcpp/rclcpp.hpp>
#endif

int main(int argc, char** argv) {
  cbot::base::Logger::Init("middle_platform");

  std::string config_dir = "middle_platform/configs";
  for (int i = 1; i + 1 < argc; ++i) {
    if (std::string(argv[i]) == "--config-dir") {
      config_dir = argv[i + 1];
    }
  }

  auto product_res = cbot::base::ConfigLoader::LoadProductYaml(
      config_dir + "/products/mower_demo.yaml");
  if (!product_res) {
    CBOT_LOG_ERROR("app", "Failed to load product config: " << product_res.message());
    return 1;
  }
  const auto& product = product_res.value();
  CBOT_LOG_INFO("app", "Loaded SKU=" << product.sku_id << " category=" << product.category
                                     << " low_bat=" << product.low_battery_dock_pct
                                     << "% lease_ttl=" << product.lease_ttl_ms << "ms");

  auto wf_res = cbot::base::ConfigLoader::LoadWorkflowYaml(
      config_dir + "/workflows/" + product.default_workflow);
  if (!wf_res) {
    CBOT_LOG_ERROR("app", "Failed to load workflow: " << wf_res.message());
    return 1;
  }

  // Assemble layers strictly following V2 dependency rules.
  cbot::base::SystemMonotonicClock clock;
  cbot::core::BrainEngine engine(clock, product.lease_ttl_ms);
  cbot::base::SimpleYamlWorkflowRunner wf_runner;
  cbot::biz::RegisterDemoActions(wf_runner, engine);
  auto load_res = wf_runner.Load(wf_res.value());
  if (!load_res) {
    CBOT_LOG_ERROR("app", "Workflow load failed: " << load_res.message());
    return 1;
  }
  engine.SetWorkflowRunner(&wf_runner);

  cbot::modules::McuDomainModule mcu_domain;
  cbot::modules::GnssModule gnss_mod;
  cbot::adapters::HwaAdapter hwa_adapter;
  cbot::adapters::AlgoAdapter algo_adapter;
  cbot::adapters::NetOsAdapter net_os_adapter;
  cbot::adapters::SimAdapter sim_adapter;
  cbot::biz::TopStateController top_states;
  cbot::services::ConnectivityService connectivity_svc;
  cbot::services::MapService map_svc;
  cbot::services::HmiService hmi_svc;
  cbot::base::BackgroundPool bg_pool(2);
  cbot::services::CloudSyncService cloud_sync(bg_pool);

  engine.SetIntentFlusher([&](const std::vector<cbot::core::OutputIntent>& intents) {
    for (const auto& intent : intents) {
      hwa_adapter.SendIntent(intent);
      algo_adapter.SendIntent(intent);
    }
  });

#if defined(CBOT_ENABLE_ROS2)
  rclcpp::init(argc, argv);
  auto node = std::make_shared<rclcpp::Node>("middle_platform_node");
  auto main_group = node->create_callback_group(rclcpp::CallbackGroupType::MutuallyExclusive);
  auto timer = node->create_wall_timer(
      std::chrono::milliseconds(20),
      [&]() {
        for (const auto& done : bg_pool.DrainCompleted()) {
          CBOT_LOG_INFO("app", "bg done: " << done.task_tag << " -> " << done.detail);
        }
        engine.TickOnce();
        top_states.SyncTo(engine.State().task.top_state);
      },
      main_group);
  (void)timer;
  rclcpp::executors::MultiThreadedExecutor exec(rclcpp::ExecutorOptions{}, 2);
  exec.add_node(node);
  CBOT_LOG_INFO("app", "middle_platform_node spinning with ROS 2 MultiThreadedExecutor");
  exec.spin();
  rclcpp::shutdown();
#else
  // Standalone zero-dependency smoke run: exercises full pipeline in 5 x 20ms ticks.
  CBOT_LOG_INFO("app", "Running standalone smoke loop (engine=" << wf_runner.EngineName() << ")");
  mcu_domain.OnBatterySample(sim_adapter.MakeSimulatedBattery(85, true), engine.MutableState());
  gnss_mod.OnSample({4, 12, 31.2304, 121.4737}, engine.MutableState());
  const auto link = net_os_adapter.PollStatus();
  engine.MutableState().connectivity.wifi_connected = link.wifi_up;
  engine.MutableState().connectivity.lte_connected = link.lte_up;
  engine.MutableState().connectivity.lte_rssi = link.lte_rssi;
  map_svc.PublishSnapshot("lawn_01", "{\"regions\":2}");
  cloud_sync.EnqueueGnssReport(31.2304, 121.4737);

  auto cmd_res = engine.SubmitCommand({1, cbot::core::CommandPriority::kP4RemoteUser,
                                       cbot::core::CommandKind::kStartWork});
  if (!cmd_res) {
    CBOT_LOG_ERROR("app", "StartWork rejected: " << cmd_res.message());
    return 1;
  }

  for (int i = 0; i < 5; ++i) {
    for (const auto& done : bg_pool.DrainCompleted()) {
      CBOT_LOG_INFO("app", "bg done: " << done.task_tag << " -> " << done.detail);
    }
    engine.TickOnce();
    top_states.SyncTo(engine.State().task.top_state);
    auto snap = engine.Mirror().Snapshot();
    const auto led = hmi_svc.ResolveLed(*snap);
    const auto uplink = connectivity_svc.SelectUplink(snap->connectivity);
    CBOT_LOG_INFO("app", "tick=" << snap->task.tick_count
                                 << " state=" << cbot::core::TopStateName(snap->task.top_state)
                                 << " led=" << static_cast<int>(led)
                                 << " uplink=" << static_cast<int>(uplink)
                                 << " map_ver=" << map_svc.LatestSnapshot()->version);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
#endif

  return 0;
}
