#include "biz/actions/action_registry.hpp"

#include "cbot/base/utils/log.hpp"

namespace cbot::biz {

void RegisterDemoActions(base::SimpleYamlWorkflowRunner& runner, core::BrainEngine& engine) {
  runner.RegisterAction("pre_check", [&engine]() {
    const auto& st = engine.State();
    CBOT_LOG_INFO("biz.action", "pre_check: soc={}", static_cast<int>(st.battery.soc_pct));
    return (st.battery.soc_pct >= 10) ? base::ActionStatus::kSuccess : base::ActionStatus::kFailure;
  });

  runner.RegisterAction("dummy_undock", [&engine]() {
    core::OutputIntent nav;
    nav.kind = core::IntentKind::kSetNavGoal;
    nav.flag = true;
    nav.note = "dummy_undock";
    engine.EmitIntent(nav);
    return base::ActionStatus::kSuccess;
  });

  runner.RegisterAction("dummy_mow", [&engine]() {
    core::OutputIntent blade;
    blade.kind = core::IntentKind::kSetBladeEnable;
    blade.flag = true;
    blade.note = "dummy_mow";
    engine.EmitIntent(blade);
    return base::ActionStatus::kSuccess;
  });
}

}  // namespace cbot::biz
