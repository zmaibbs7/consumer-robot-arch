#include "adapters/iot/iot_adapter.hpp"

#include "cbot/base/runtime/json_codec.hpp"

namespace cbot::adapters {

base::Result<std::string> IotAdapter::ValidateIncomingJson(const std::string& raw_json) const {
  return base::JsonCodec::ValidateRawJson(raw_json);
}

}  // namespace cbot::adapters
