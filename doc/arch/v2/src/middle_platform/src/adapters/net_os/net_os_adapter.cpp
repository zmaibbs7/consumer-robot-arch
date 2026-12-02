#include "adapters/net_os/net_os_adapter.hpp"

#include "cbot/base/utils/log.hpp"

namespace cbot::adapters {

NetLinkStatus NetOsAdapter::PollStatus() const {
  return NetLinkStatus{true, true, -75};
}

void NetOsAdapter::RequestLteReset() {
  CBOT_LOG_WARN("adapter.net_os", "4G/LTE modem reset requested (stub)");
}

}  // namespace cbot::adapters
