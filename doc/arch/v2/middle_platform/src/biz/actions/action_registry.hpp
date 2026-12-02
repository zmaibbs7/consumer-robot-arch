#pragma once

#include "cbot/base/utils/workflow.hpp"
#include "cbot/core/engine/brain_engine.hpp"

namespace cbot::biz {

// Registers standard atomic actions into the workflow runner.
// Actions ONLY read RobotState and emit OutputIntents (never publish ROS directly or mutate HMI).
void RegisterDemoActions(base::SimpleYamlWorkflowRunner& runner, core::BrainEngine& engine);

}  // namespace cbot::biz
