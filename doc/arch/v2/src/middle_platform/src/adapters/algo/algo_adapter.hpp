#pragma once

#include "cbot/core/engine/brain_engine.hpp"

namespace cbot::adapters {

class AlgoAdapter {
 public:
  void SendIntent(const core::OutputIntent& intent);
};

}  // namespace cbot::adapters
