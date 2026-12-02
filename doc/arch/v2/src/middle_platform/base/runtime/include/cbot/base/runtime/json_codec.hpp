#pragma once

#include <string>

#include "cbot/base/utils/error_code.hpp"

#if defined(CBOT_HAS_NLOHMANN_JSON)
#include <nlohmann/json.hpp>
#endif

namespace cbot::base {

// Thin JSON wrapper placeholder in base/runtime (backed by nlohmann/json in full builds).
class JsonCodec {
 public:
  static Result<std::string> ValidateRawJson(const std::string& raw) {
#if defined(CBOT_HAS_NLOHMANN_JSON)
    try {
      auto parsed = nlohmann::json::parse(raw);
      return Result<std::string>::Ok(parsed.dump());
    } catch (const std::exception& e) {
      return Result<std::string>::Err(ErrorCode::kConfigParseFailed, e.what());
    }
#else
    if (raw.empty() || (raw.front() != '{' && raw.front() != '[')) {
      return Result<std::string>::Err(ErrorCode::kConfigParseFailed, "Invalid JSON payload");
    }
    return Result<std::string>::Ok(raw);
#endif
  }
};

}  // namespace cbot::base
