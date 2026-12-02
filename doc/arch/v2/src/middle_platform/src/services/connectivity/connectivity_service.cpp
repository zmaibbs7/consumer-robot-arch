#include "services/connectivity/connectivity_service.hpp"

namespace cbot::services {

ActiveUplink ConnectivityService::SelectUplink(const core::ConnectivitySlice& net) const noexcept {
  if (net.ble_connected) {
    return ActiveUplink::kBle;
  }
  if (net.wifi_connected) {
    return ActiveUplink::kWifi;
  }
  if (net.lte_connected) {
    return ActiveUplink::kLte4G;
  }
  return ActiveUplink::kNone;
}

int ConnectivityService::HeartbeatIntervalSec(ActiveUplink link) const noexcept {
  switch (link) {
    case ActiveUplink::kBle:   return 1;
    case ActiveUplink::kWifi:  return 300;   // 5 min
    case ActiveUplink::kLte4G: return 1800;  // 30 min (4G traffic saving)
    case ActiveUplink::kNone:  return 0;
  }
  return 0;
}

}  // namespace cbot::services
