#include <gtest/gtest.h>

#include <vector>

#include "cbot/base/utils/clock.hpp"
#include "cbot/base/utils/workflow.hpp"
#include "cbot/core/engine/brain_engine.hpp"

// Pure cbot_core unit test: links ONLY cbot_core + cbot_base_utils (no rclcpp, no base_runtime).
TEST(CoreEngineTest, WorkflowRetrySafetyVetoAndArbitration) {
  using namespace cbot::base;
  using namespace cbot::core;

  FakeClock clock(1000);
  BrainEngine engine(clock, 300);

  SimpleYamlWorkflowRunner runner;
  int flaky_calls = 0;
  runner.RegisterAction("step_a", []() { return ActionStatus::kSuccess; });
  runner.RegisterAction("step_b", [&]() {
    ++flaky_calls;
    if (flaky_calls == 1) {
      return ActionStatus::kFailure;
    }
    OutputIntent blade;
    blade.kind = IntentKind::kSetBladeEnable;
    blade.flag = true;
    blade.note = "mow";
    engine.EmitIntent(blade);
    return ActionStatus::kSuccess;
  });

  WorkflowSpec spec;
  spec.name = "unit_test_wf";
  spec.steps = {
      {"step_a", 1000, 0},
      {"step_b", 1000, 1},
  };
  ASSERT_TRUE(runner.Load(spec).has_value());
  engine.SetWorkflowRunner(&runner);

  std::vector<OutputIntent> last_flushed;
  engine.SetIntentFlusher([&](const std::vector<OutputIntent>& intents) {
    last_flushed = intents;
  });

  ASSERT_TRUE(
      engine.SubmitCommand({1, CommandPriority::kP4RemoteUser, CommandKind::kStartWork}).has_value());
  EXPECT_EQ(engine.State().task.top_state, TopState::kWorking);
  EXPECT_EQ(engine.State().task.control_mode, MotionControlMode::kNavCtrl);

  engine.TickOnce();
  clock.AdvanceMs(20);
  engine.TickOnce();
  clock.AdvanceMs(20);
  engine.TickOnce();
  EXPECT_EQ(flaky_calls, 2);
  EXPECT_EQ(engine.State().task.top_state, TopState::kStandby);
  EXPECT_EQ(engine.State().task.control_mode, MotionControlMode::kIdle);

  engine.MutableState().safety.lifted = true;
  OutputIntent unsafe_blade;
  unsafe_blade.kind = IntentKind::kSetBladeEnable;
  unsafe_blade.flag = true;
  engine.EmitIntent(unsafe_blade);
  engine.TickOnce();

  EXPECT_EQ(engine.State().task.top_state, TopState::kEmergencyStop);
  EXPECT_EQ(engine.LastVetoCount(), 1u);
  bool blade_forced_off = false;
  for (const auto& intent : last_flushed) {
    if (intent.kind == IntentKind::kSetBladeEnable) {
      EXPECT_FALSE(intent.flag);
      blade_forced_off = true;
    }
    if (intent.kind == IntentKind::kSendControlLease) {
      EXPECT_EQ(intent.control_mode, MotionControlMode::kIdle);
    }
  }
  EXPECT_TRUE(blade_forced_off);

  auto rej = engine.SubmitCommand({2, CommandPriority::kP4RemoteUser, CommandKind::kStartWork});
  ASSERT_FALSE(rej.has_value());
  EXPECT_EQ(rej.error().code, ErrorCode::kRejectedByArbitrator);

  engine.MutableState().safety.lifted = false;
  EXPECT_TRUE(
      engine.SubmitCommand({3, CommandPriority::kP2LocalButton, CommandKind::kResetEstop}).has_value());
  EXPECT_EQ(engine.State().task.top_state, TopState::kStandby);
}
