#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "cbot/base/utils/clock.hpp"
#include "cbot/base/utils/error_code.hpp"

namespace cbot::base {

enum class ActionStatus {
  kIdle = 0,
  kRunning = 1,
  kSuccess = 2,
  kFailure = 3,
};

struct WorkflowStepSpec {
  std::string action;
  std::int64_t timeout_ms{5000};
  int max_retries{0};
};

struct WorkflowSpec {
  std::string name;
  std::vector<WorkflowStepSpec> steps;
};

using ActionFn = std::function<ActionStatus()>;

// Unified abstraction for workflow orchestration.
// - V2 default implementation: SimpleYamlWorkflowRunner (simple, transparent, zero BT deps).
// - Future comparison/evolution: BtCppWorkflowRunner (BehaviorTree.CPP v4) plugs in here
//   without changing core/, modules/, or biz/states/.
class IWorkflowRunner {
 public:
  virtual ~IWorkflowRunner() = default;
  virtual const char* EngineName() const noexcept = 0;
  virtual Result<void> Load(const WorkflowSpec& spec) = 0;
  virtual ActionStatus Tick(const IClock& clock) = 0;
  virtual void Reset() = 0;
};

// Lightweight sequential runner with per-step retry and logical-clock timeout.
class SimpleYamlWorkflowRunner final : public IWorkflowRunner {
 public:
  void RegisterAction(const std::string& name, ActionFn fn);

  const char* EngineName() const noexcept override { return "SimpleYamlWorkflowRunner"; }
  Result<void> Load(const WorkflowSpec& spec) override;
  ActionStatus Tick(const IClock& clock) override;
  void Reset() override;

  std::size_t CurrentStepIndex() const noexcept { return current_step_; }

 private:
  std::unordered_map<std::string, ActionFn> registry_;
  WorkflowSpec spec_;
  bool loaded_{false};
  std::size_t current_step_{0};
  int current_retries_{0};
  bool step_started_{false};
  std::int64_t step_start_ms_{0};
};

}  // namespace cbot::base
