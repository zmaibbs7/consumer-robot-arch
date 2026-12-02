#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>

#include "cbot/base/runtime/config_loader.hpp"
#include "cbot/base/runtime/thread_pool.hpp"
#include "cbot/base/utils/clock.hpp"
#include "cbot/core/engine/brain_engine.hpp"
#include "services/cloud_sync/cloud_sync_service.hpp"
#include "services/map/map_service.hpp"

// Smoke test:
// 1. Verifies 20ms main-thread tick duration watchdog stays well under budget (< 5ms).
// 2. Verifies BackgroundPool -> DoneQueue handoff without blocking main thread.
// 3. Verifies immutable MapSnapshot versioned reads.
int main() {
  using namespace cbot;

  base::SystemMonotonicClock clock;
  core::BrainEngine engine(clock, 300);
  base::BackgroundPool pool(2);
  services::CloudSyncService cloud(pool);
  services::MapService map_svc;

  map_svc.PublishSnapshot("lawn_a", "{\"area\":1200}");
  auto snap1 = map_svc.LatestSnapshot();
  assert(snap1->version == 1 && snap1->map_id == "lawn_a");

  cloud.EnqueueGnssReport(31.23, 121.47);
  cloud.EnqueueFileUpload("/data/log/demo.tar.gz");

  std::size_t completed = 0;
  for (int i = 0; i < 20; ++i) {
    const auto t0 = std::chrono::steady_clock::now();
    engine.TickOnce();
    const auto elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(
                                std::chrono::steady_clock::now() - t0)
                                .count();
    // CI watchdog threshold: each empty/core tick must stay far below 20ms (20,000us).
    assert(elapsed_us < 5000);

    completed += pool.DrainCompleted().size();
    if (completed >= 2) {
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  assert(completed == 2);

  // Verify product config inheritance (mower_demo.yaml extends mower_base.yaml).
  auto cfg = base::ConfigLoader::LoadProductYaml("middle_platform/configs/products/mower_demo.yaml");
  assert(cfg.ok());
  assert(cfg.value().sku_id == "mower_demo_rtk");
  assert(cfg.value().has_rtk);
  assert(cfg.value().has_4g);
  assert(cfg.value().low_battery_dock_pct == 20);  // overridden from base 15

  std::cout << "[PASS] test_tick_watchdog\n";
  return 0;
}
