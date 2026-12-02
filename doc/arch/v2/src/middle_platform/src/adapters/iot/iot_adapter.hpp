#pragma once

#include <string>

#include "cbot/base/utils/error_code.hpp"

namespace cbot::adapters {

// IoT adapter: bridges system-base IoT daemon (e.g. dmiot IPC) without embedding MQTT in middle-platform.
class IotAdapter {
 public:
  base::Result<std::string> ValidateIncomingJson(const std::string& raw_json) const;
};

}  // namespace cbot::adapters
