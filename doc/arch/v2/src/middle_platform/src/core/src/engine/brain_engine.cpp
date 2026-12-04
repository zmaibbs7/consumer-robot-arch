#include "cbot/core/engine/brain_engine.hpp"

#include "cbot/base/utils/log.hpp"

namespace cbot::core {

BrainEngine::BrainEngine(const base::IClock& clock, std::uint32_t lease_ttl_ms)
    : clock_(clock), lease_ttl_ms_(lease_ttl_ms) {
  mirror_.Publish(state_);
}

void BrainEngine::SetIntentFlusher(std::function<void(const std::vector<OutputIntent>&)> flusher) {
  flusher_ = std::move(flusher);
}

base::Result<void> BrainEngine::SubmitCommand(const UserCommand& cmd) {
  if (cmd.kind == CommandKind::kTriggerEstop) {
    state_.safety.hw_estop_latched = true;
    state_.task.top_state = TopState::kEmergencyStop;
    state_.task.control_mode = MotionControlMode::kIdle;
    if (workflow_ != nullptr) {
      workflow_->Reset();
    }
    return base::Ok();
  }

  if (cmd.kind == CommandKind::kResetEstop) {
    if (state_.safety.lifted) {
      return base::Err(base::ErrorCode::kVetoedBySafety, "Cannot reset estop while lifted");
    }
    state_.safety.hw_estop_latched = false;
    state_.task.top_state = TopState::kStandby;
    return base::Ok();
  }

  if (state_.task.top_state == TopState::kEmergencyStop || state_.safety.hw_estop_latched) {
    return base::Err(base::ErrorCode::kRejectedByArbitrator, "Rejected while in EmergencyStop");
  }

  if (cmd.priority == CommandPriority::kP2LocalButton && state_.safety.child_lock) {
    return base::Err(base::ErrorCode::kRejectedByArbitrator, "Rejected due to child lock");
  }

  switch (cmd.kind) {
    case CommandKind::kStartWork:
      state_.task.top_state = TopState::kWorking;
      state_.task.control_mode = MotionControlMode::kNavCtrl;
      if (workflow_ != nullptr) {
        workflow_->Reset();
      }
      return base::Ok();
    case CommandKind::kStopWork:
      state_.task.top_state = TopState::kStandby;
      state_.task.control_mode = MotionControlMode::kIdle;
      if (workflow_ != nullptr) {
        workflow_->Reset();
      }
      return base::Ok();
    case CommandKind::kStartPairNet:
      state_.task.top_state = TopState::kPairNet;
      state_.task.control_mode = MotionControlMode::kIdle;
      return base::Ok();
    case CommandKind::kNone:
    case CommandKind::kTriggerEstop:
    case CommandKind::kResetEstop:
      break;
  }
  return base::Ok();
}

void BrainEngine::EmitIntent(OutputIntent intent) {
  pending_intents_.push_back(std::move(intent));
}

void BrainEngine::ApplySafetyShield() {
  last_veto_count_ = 0;
  const bool unsafe = state_.safety.hw_estop_latched || state_.safety.lifted ||
                      state_.task.top_state == TopState::kEmergencyStop;
  if (!unsafe) {
    return;
  }

  state_.task.control_mode = MotionControlMode::kIdle;
  for (auto& intent : pending_intents_) {
    if (intent.kind == IntentKind::kSetBladeEnable && intent.flag) {
      intent.flag = false;
      intent.note = "vetoed_by_safety_shield";
      ++last_veto_count_;
    } else if (intent.kind == IntentKind::kSetNavGoal && intent.flag) {
      intent.flag = false;
      intent.note = "vetoed_by_safety_shield";
      ++last_veto_count_;
    } else if (intent.kind == IntentKind::kSendControlLease) {
      intent.control_mode = MotionControlMode::kIdle;
    }
  }
}

void BrainEngine::TickOnce() {
  ++state_.task.tick_count;

  if ((state_.safety.hw_estop_latched || state_.safety.lifted) &&
      state_.task.top_state != TopState::kEmergencyStop) {
    state_.task.top_state = TopState::kEmergencyStop;
    state_.task.control_mode = MotionControlMode::kIdle;
    if (workflow_ != nullptr) {
      workflow_->Reset();
    }
  }

  if (state_.task.top_state == TopState::kWorking && workflow_ != nullptr) {
    const auto status = workflow_->Tick(clock_);
    if (status == base::ActionStatus::kSuccess) {
      CBOT_LOG_INFO("core", "workflow completed -> returning to Standby");
      state_.task.top_state = TopState::kStandby;
      state_.task.control_mode = MotionControlMode::kIdle;
    } else if (status == base::ActionStatus::kFailure) {
      CBOT_LOG_WARN("core", "workflow failed -> entering Fault");
      state_.task.top_state = TopState::kFault;
      state_.task.control_mode = MotionControlMode::kIdle;
    }
  }

  ++state_.task.lease_seq;
  OutputIntent lease;
  lease.kind = IntentKind::kSendControlLease;
  lease.control_mode = state_.task.control_mode;
  lease.lease_seq = state_.task.lease_seq;
  lease.ttl_ms = lease_ttl_ms_;
  pending_intents_.push_back(std::move(lease));

  ApplySafetyShield();
  mirror_.Publish(state_);

  if (flusher_ && !pending_intents_.empty()) {
    flusher_(pending_intents_);
  }
  pending_intents_.clear();
}

}  // namespace cbot::core
