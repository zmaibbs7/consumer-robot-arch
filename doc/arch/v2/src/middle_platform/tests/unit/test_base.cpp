#include <gtest/gtest.h>

#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

#include <httplib/httplib.h>

#include "cbot/base/runtime/atomic_file.hpp"
#include "cbot/base/runtime/config_loader.hpp"
#include "cbot/base/runtime/http_client.hpp"
#include "cbot/base/runtime/json_codec.hpp"
#include "cbot/base/runtime/thread_pool.hpp"
#include "cbot/base/utils/clock.hpp"
#include "cbot/base/utils/enum_utils.hpp"
#include "cbot/base/utils/error_code.hpp"
#include "cbot/base/utils/hfsm.hpp"
#include "cbot/base/utils/log.hpp"
#include "cbot/base/utils/workflow.hpp"

namespace {

enum class DemoState { kIdle, kRun, kStop };

}  // namespace

TEST(BaseUtilsTest, MagicEnumExpectedClockAndFsm) {
  using namespace cbot::base;

  // 1. magic_enum
  EXPECT_EQ(EnumName(DemoState::kRun), "kRun");
  EXPECT_EQ(ErrorCodeName(ErrorCode::kLeaseExpired), "kLeaseExpired");

  // 2. tl::expected (Result<T>)
  Result<int> ok_res = Ok(42);
  ASSERT_TRUE(ok_res.has_value());
  EXPECT_EQ(*ok_res, 42);

  Result<int> err_res = Err(ErrorCode::kConfigInvalid, "bad field");
  ASSERT_FALSE(err_res.has_value());
  EXPECT_EQ(err_res.error().code, ErrorCode::kConfigInvalid);
  EXPECT_EQ(err_res.error().message, "bad field");

  // 3. FakeClock + DeadlineTimer
  FakeClock clock(100);
  DeadlineTimer timer;
  timer.Start(clock, 300);
  EXPECT_FALSE(timer.Expired(clock));
  EXPECT_EQ(timer.RemainingMs(clock), 300);
  clock.AdvanceMs(300);
  EXPECT_TRUE(timer.Expired(clock));
  EXPECT_EQ(timer.RemainingMs(clock), 0);

  // 4. SimpleFsm
  int enters = 0;
  int exits = 0;
  SimpleFsm<DemoState> fsm(DemoState::kIdle);
  fsm.Register(DemoState::kIdle, {[&]() { ++enters; }, nullptr, [&]() { ++exits; }});
  fsm.Register(DemoState::kRun, {[&]() { ++enters; }, nullptr, nullptr});
  fsm.Start();
  EXPECT_TRUE(fsm.TransitionTo(DemoState::kRun));
  EXPECT_FALSE(fsm.TransitionTo(DemoState::kRun));
  EXPECT_EQ(fsm.Current(), DemoState::kRun);
  EXPECT_EQ(enters, 2);
  EXPECT_EQ(exits, 1);
}

TEST(BaseRuntimeTest, JsonAtomicFileYamlAndBsThreadPool) {
  using namespace cbot::base;

  // 1. nlohmann/json + AtomicFile roundtrip
  const std::string tmp_json = "/tmp/cbot_test_base_state.json";
  Json doc = {{"sku", "mower_demo_rtk"}, {"soc", 88}, {"active", true}};
  ASSERT_TRUE(JsonCodec::SaveFileAtomic(tmp_json, doc).has_value());

  auto loaded = JsonCodec::LoadFile(tmp_json);
  ASSERT_TRUE(loaded.has_value()) << loaded.error().message;
  EXPECT_EQ(JsonCodec::GetOr<std::string>(*loaded, "sku", ""), "mower_demo_rtk");
  EXPECT_EQ(JsonCodec::GetOr<int>(*loaded, "soc", 0), 88);
  EXPECT_EQ(JsonCodec::GetOr<int>(*loaded, "missing", 99), 99);
  std::remove(tmp_json.c_str());

  // 2. yaml-cpp inheritance loading
  const std::string cfg_dir = CBOT_TEST_CONFIG_DIR;
  auto prod = ConfigLoader::LoadProductYaml(cfg_dir + "/products/mower_demo.yaml");
  ASSERT_TRUE(prod.has_value()) << prod.error().message;
  EXPECT_EQ(prod->sku_id, "mower_demo_rtk");
  EXPECT_EQ(prod->low_battery_dock_pct, 20);
  EXPECT_TRUE(prod->has_ble);

  // 3. BS::thread_pool + DoneQueue
  BackgroundPool pool(2);
  for (int i = 0; i < 4; ++i) {
    pool.Submit("job_" + std::to_string(i), [i]() {
      return BackgroundResult{"job_" + std::to_string(i), ErrorCode::kOk, std::to_string(i * 10)};
    });
  }
  pool.WaitAll();
  auto done = pool.DrainCompleted();
  EXPECT_EQ(done.size(), 4u);
  EXPECT_EQ(pool.PendingCount(), 0u);
}

TEST(BaseRuntimeTest, HttpClientLiveLocalhostRoundtrip) {
  using namespace cbot::base;

  // Spin up an in-process localhost httplib::Server on an ephemeral OS port.
  httplib::Server svr;
  svr.Get("/ping", [](const httplib::Request&, httplib::Response& res) {
    res.set_content("{\"pong\":true}", "application/json");
  });
  svr.Post("/echo", [](const httplib::Request& req, httplib::Response& res) {
    res.set_content(req.body, "application/json");
  });

  const int port = svr.bind_to_any_port("127.0.0.1");
  ASSERT_GT(port, 0);
  std::thread server_thread([&svr]() { svr.listen_after_bind(); });

  const std::string base_url = "http://127.0.0.1:" + std::to_string(port);
  HttpOptions opts;
  opts.connect_timeout_sec = 2;
  opts.read_timeout_sec = 2;

  auto get_res = HttpClient::Get(base_url, "/ping", opts);
  ASSERT_TRUE(get_res.has_value()) << get_res.error().message;
  EXPECT_EQ(get_res->status_code, 200);
  auto get_json = JsonCodec::Parse(get_res->body);
  ASSERT_TRUE(get_json.has_value());
  EXPECT_TRUE(JsonCodec::GetOr<bool>(*get_json, "pong", false));

  auto post_res = HttpClient::PostJson(base_url, "/echo", "{\"soc\":85}", opts);
  ASSERT_TRUE(post_res.has_value()) << post_res.error().message;
  EXPECT_EQ(post_res->status_code, 200);
  EXPECT_EQ(post_res->body, "{\"soc\":85}");

  svr.stop();
  server_thread.join();
}
