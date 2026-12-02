#include "cbot/base/utils/workflow.hpp"

#include "cbot/base/utils/log.hpp"

namespace cbot::base {

void SimpleYamlWorkflowRunner::RegisterAction(const std::string& name, ActionFn fn) {
  registry_[name] = std::move(fn);
}

Result<void> SimpleYamlWorkflowRunner::Load(const WorkflowSpec& spec) {
  for (const auto& step : spec.steps) {
    if (registry_.find(step.action) == registry_.end()) {
      return Result<void>::Err(ErrorCode::kActionNotRegistered,
                               "Unregistered workflow action: " + step.action);
    }
  }
  spec_ = spec;
  loaded_ = true;
  Reset();
  return Result<void>::Ok();
}

void SimpleYamlWorkflowRunner::Reset() {
  current_step_ = 0;
  current_retries_ = 0;
  step_started_ = false;
  step_start_ms_ = 0;
}

ActionStatus SimpleYamlWorkflowRunner::Tick(const IClock& clock) {
  if (!loaded_ || spec_.steps.empty()) {
    return ActionStatus::kIdle;
  }
  if (current_step_ >= spec_.steps.size()) {
    return ActionStatus::kSuccess;
  }

  const auto& step = spec_.steps[current_step_];
  const std::int64_t now_ms = clock.NowMs();
  if (!step_started_) {
    step_started_ = true;
    step_start_ms_ = now_ms;
  }

  if (step.timeout_ms > 0 && (now_ms - step_start_ms_) >= step.timeout_ms) {
    CBOT_LOG_WARN("workflow", "step '" << step.action << "' timed out");
    if (current_retries_ < step.max_retries) {
      ++current_retries_;
      step_started_ = false;
      return ActionStatus::kRunning;
    }
    return ActionStatus::kFailure;
  }

  auto it = registry_.find(step.action);
  if (it == registry_.end()) {
    return ActionStatus::kFailure;
  }

  const ActionStatus status = it->second();
  if (status == ActionStatus::kRunning) {
    return ActionStatus::kRunning;
  }
  if (status == ActionStatus::kSuccess) {
    ++current_step_;
    current_retries_ = 0;
    step_started_ = false;
    return (current_step_ >= spec_.steps.size()) ? ActionStatus::kSuccess : ActionStatus::kRunning;
  }

  // ActionStatus::kFailure
  if (current_retries_ < step.max_retries) {
    ++current_retries_;
    step_started_ = false;
    return ActionStatus::kRunning;
  }
  return ActionStatus::kFailure;
}

}  // namespace cbot::base
