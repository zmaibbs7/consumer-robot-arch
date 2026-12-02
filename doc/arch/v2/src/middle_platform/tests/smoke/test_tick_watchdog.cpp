#include <gtest/gtest.h>

#include <chrono>
#include <string>
#include <thread>

#include "cbot/base/runtime/config_loader.hpp"
#include "cbot/base/runtime/thread_pool.hpp"
#include "cbot/base/utils/clock.hpp"
#include "cbot/core/engine/brain_engine.hpp"
#include "services/cloud_sync/cloud_sync_service.hpp"
#include "services/map/map_service.hpp"

TEST(TickWatchdogSmokeTest, TickBudgetDoneQueueAndYamlInheritance) {
  using namespace cbot;

  base::SystemMonotonicClock clock;
  core::BrainEngine engine(clock, 300);
  base::BackgroundPool pool(2);
  services::CloudSyncService cloud(pool);
  services::MapService map_svc;

  map_svc.PublishSnapshot("lawn_a", "{\"area\":1200}");
  auto snap1 = map_svc.LatestSnapshot();
  EXPECT_EQ(snap1->version, 1u);
  EXPECT_EQ(snap1->map_id, "lawn_a");

  cloud.EnqueueGnssReport(31.23, 121.47);
  cloud.EnqueueFileUpload("/data/log/demo.tar.gz");

  std::size_t completed = 0;
  for (int i = 0; i < 40; ++i) {
    const auto t0 = std::chrono::steady_clock::now();
    engine.TickOnce();
    const auto elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(
                                std::chrono::steady_clock::now() - t0)
                                .count();
    // CI watchdog threshold: each core tick must stay far below 20ms (20,000us).
    EXPECT_LT(elapsed_us, 5000);

    completed += pool.DrainCompleted().size();
    if (completed >= 2) {
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  EXPECT_EQ(completed, 2u);

  // Verify product YAML inheritance using real yaml-cpp inside container.
  const std::string cfg_dir = CBOT_TEST_CONFIG_DIR;
  auto cfg = base::ConfigLoader::LoadProductYaml(cfg_dir + "/products/mower_demo.yaml");
  ASSERT_TRUE(cfg.ok()) << cfg.message();
  EXPECT_EQ(cfg.value().sku_id, "mower_demo_rtk");
  EXPECT_TRUE(cfg.value().has_rtk);
  EXPECT_TRUE(cfg.value().has_4g);
  EXPECT_EQ(cfg.value().low_battery_dock_pct, 20);  // overridden from mower_base.yaml (15)

  auto wf = base::ConfigLoader::LoadWorkflowYaml(cfg_dir + "/workflows/" + cfg.value().default_workflow);
  ASSERT_TRUE(wf.ok()) << wf.message();
  EXPECT_EQ(wf.value().name, "demo_work");
  EXPECT_EQ(wf.value().steps.size(), 3u);
}
