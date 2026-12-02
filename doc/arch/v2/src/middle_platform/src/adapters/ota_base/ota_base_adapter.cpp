#include "adapters/ota_base/ota_base_adapter.hpp"

#include "cbot/base/utils/log.hpp"

namespace cbot::adapters {

void OtaBaseAdapter::AuthorizeUpgrade() {
  CBOT_LOG_INFO("adapter.ota_base", "OTA upgrade authorized (stub)");
}

}  // namespace cbot::adapters
