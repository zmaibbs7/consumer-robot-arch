#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "cbot/base/utils/clock.hpp"
#include "cbot/base/utils/error_code.hpp"
#include "cbot/base/utils/workflow.hpp"
#include "cbot/core/state/robot_state.hpp"

namespace cbot::core {

enum class CommandPriority : std::uint8_t {
  kP0Safety = 0,
  kP1Fault = 1,
  kP2LocalButton = 2,
  kP3Survival = 3,
  kP4RemoteUser = 4,
  kP5Schedule = 5,
};

enum class CommandKind : std::uint8_t {
  kNone = 0,
  kStartWork,
  kStopWork,
  kStartPairNet,
  kTriggerEstop,
  kResetEstop,
};

struct UserCommand {
  std::uint64_t cmd_id{0};
  CommandPriority priority{CommandPriority::kP4RemoteUser};
  CommandKind kind{CommandKind::kNone};
};

enum class IntentKind : std::uint8_t {
  kSetBladeEnable = 0,
  kSetNavGoal,
  kSendControlLease,
  kNotifyVoice,
};

struct OutputIntent {
  IntentKind kind{IntentKind::kNotifyVoice};
  bool flag{false};
  MotionControlMode control_mode{MotionControlMode::kIdle};
  std::uint32_t lease_seq{0};
  std::uint32_t ttl_ms{300};
  std::string note;
};

// Pure middle-platform decision engine (depends ONLY on base_utils).
// Runs exclusively on main_ros_thread at 20ms tick cadence.
class BrainEngine {
 public:
  explicit BrainEngine(const base::IClock& clock, std::uint32_t lease_ttl_ms = 300);

  void SetWorkflowRunner(base::IWorkflowRunner* runner) noexcept { workflow_ = runner; }
  void SetIntentFlusher(std::function<void(const std::vector<OutputIntent>&)> flusher);

  // Direct SSOT state access for main-thread modules/biz.
  RobotState& MutableState() noexcept { return state_; }
  const RobotState& State() const noexcept { return state_; }
  const StateMirror& Mirror() const noexcept { return mirror_; }

  // Enqueue command / intent during a tick (flushed only after SafetyShield).
  base::Result<void> SubmitCommand(const UserCommand& cmd);
  void EmitIntent(OutputIntent intent);

  // Single 20ms deterministic decision tick.
  void TickOnce();

  std::size_t LastVetoCount() const noexcept { return last_veto_count_; }

 private:
  void ApplySafetyShield();

  const base::IClock& clock_;
  std::uint32_t lease_ttl_ms_{300};
  RobotState state_;
  StateMirror mirror_;
  base::IWorkflowRunner* workflow_{nullptr};
  std::vector<OutputIntent> pending_intents_;
  std::function<void(const std::vector<OutputIntent>&)> flusher_;
  std::size_t last_veto_count_{0};
};

}  // namespace cbot::core
