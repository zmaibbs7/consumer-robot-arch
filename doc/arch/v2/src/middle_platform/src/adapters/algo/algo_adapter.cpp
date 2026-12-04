#include "adapters/algo/algo_adapter.hpp"

#include "cbot/base/utils/log.hpp"

namespace cbot::adapters {

void AlgoAdapter::SendIntent(const core::OutputIntent& intent) {
  if (intent.kind == core::IntentKind::kSetNavGoal) {
    CBOT_LOG_INFO("adapter.algo", "send NavGoal active={} note={}", intent.flag, intent.note);
  }
}

}  // namespace cbot::adapters
