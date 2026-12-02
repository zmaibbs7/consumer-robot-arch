#pragma once

namespace cbot::adapters {

// System-base OTA flash daemon boundary adapter.
class OtaBaseAdapter {
 public:
  void AuthorizeUpgrade();
};

}  // namespace cbot::adapters
