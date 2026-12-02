#include "adapters/hwa/hwa_adapter.hpp"

#include "cbot/base/utils/log.hpp"

namespace cbot::adapters {

bool HwaAdapter::DecodeBatteryFrame(std::uint16_t msg_id,
                                    const std::vector<std::uint8_t>& payload,
                                    modules::BatterySample& out) const {
  // Demo frame layout: msg_id=0x0101, payload[0]=soc_pct, payload[1]=flags.
  if (msg_id != 0x0101 || payload.size() < 2) {
    return false;
  }
  out.soc_pct = payload[0];
  out.on_dock_contact = (payload[1] & 0x01) != 0;
  out.is_charging = (payload[1] & 0x02) != 0;
  return true;
}

void HwaAdapter::SendIntent(const core::OutputIntent& intent) {
  if (intent.kind == core::IntentKind::kSendControlLease) {
    CBOT_LOG_DEBUG("adapter.hwa",
                   "send ControlLease mode=" << static_cast<int>(intent.control_mode)
                                             << " seq=" << intent.lease_seq
                                             << " ttl_ms=" << intent.ttl_ms);
  } else if (intent.kind == core::IntentKind::kSetBladeEnable) {
    CBOT_LOG_INFO("adapter.hwa",
                  "send BladeEnable=" << (intent.flag ? "ON" : "OFF") << " note=" << intent.note);
  }
}

}  // namespace cbot::adapters
