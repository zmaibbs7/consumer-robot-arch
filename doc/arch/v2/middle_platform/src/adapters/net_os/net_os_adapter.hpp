#pragma once

namespace cbot::adapters {

struct NetLinkStatus {
  bool wifi_up{false};
  bool lte_up{false};
  int lte_rssi{0};
};

// OS network & 4G/LTE modem boundary adapter (wpa / 4GInfo / 4GReset / route switching).
class NetOsAdapter {
 public:
  NetLinkStatus PollStatus() const;
  void RequestLteReset();
};

}  // namespace cbot::adapters
