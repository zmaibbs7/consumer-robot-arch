#include <cassert>
#include <iostream>
#include <vector>

#include "cbot/base/utils/clock.hpp"
#include "cbot/base/utils/workflow.hpp"
#include "cbot/core/engine/brain_engine.hpp"

// Pure cbot_core unit test: links ONLY cbot_core + cbot_base_utils (no rclcpp, no base_runtime).
int main() {
  using namespace cbot::base;
  using namespace cbot::core;

  FakeClock clock(1000);
  BrainEngine engine(clock, 300);

  // 1. Test SimpleYamlWorkflowRunner with retry + success.
  SimpleYamlWorkflowRunner runner;
  int flaky_calls = 0;
  runner.RegisterAction("step_a", []() { return ActionStatus::kSuccess; });
  runner.RegisterAction("step_b", [&]() {
    ++flaky_calls;
    if (flaky_calls == 1) {
      return ActionStatus::kFailure;  // First attempt fails -> should retry.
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
  auto load_res = runner.Load(spec);
  assert(load_res.ok());
  engine.SetWorkflowRunner(&runner);

  std::vector<OutputIntent> last_flushed;
  engine.SetIntentFlusher([&](const std::vector<OutputIntent>& intents) {
    last_flushed = intents;
  });

  // Start work and run 3 ticks (step_a -> step_b fail/retry -> step_b success -> Standby).
  assert(engine.SubmitCommand({1, CommandPriority::kP4RemoteUser, CommandKind::kStartWork}).ok());
  assert(engine.State().task.top_state == TopState::kWorking);
  assert(engine.State().task.control_mode == MotionControlMode::kNavCtrl);

  engine.TickOnce();
  clock.AdvanceMs(20);
  engine.TickOnce();
  clock.AdvanceMs(20);
  engine.TickOnce();
  assert(flaky_calls == 2);
  assert(engine.State().task.top_state == TopState::kStandby);
  assert(engine.State().task.control_mode == MotionControlMode::kIdle);

  // 2. Test orthogonal SafetyShield vetoes blade-enable when lifted/estop.
  engine.MutableState().safety.lifted = true;
  OutputIntent unsafe_blade;
  unsafe_blade.kind = IntentKind::kSetBladeEnable;
  unsafe_blade.flag = true;
  engine.EmitIntent(unsafe_blade);
  engine.TickOnce();

  assert(engine.State().task.top_state == TopState::kEmergencyStop);
  assert(engine.LastVetoCount() == 1);
  bool blade_forced_off = false;
  for (const auto& intent : last_flushed) {
    if (intent.kind == IntentKind::kSetBladeEnable) {
      assert(!intent.flag);
      blade_forced_off = true;
    }
    if (intent.kind == IntentKind::kSendControlLease) {
      assert(intent.control_mode == MotionControlMode::kIdle);
    }
  }
  assert(blade_forced_off);

  // 3. Test arbitrator rejects work while in EmergencyStop, and allows reset once safe.
  auto rej = engine.SubmitCommand({2, CommandPriority::kP4RemoteUser, CommandKind::kStartWork});
  assert(!rej.ok() && rej.code() == ErrorCode::kRejectedByArbitrator);

  engine.MutableState().safety.lifted = false;
  assert(engine.SubmitCommand({3, CommandPriority::kP2LocalButton, CommandKind::kResetEstop}).ok());
  assert(engine.State().task.top_state == TopState::kStandby);

  std::cout << "[PASS] test_core_engine\n";
  return 0;
}
