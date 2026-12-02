#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>

namespace cbot::base {

// Unified segmented error codes across middle-platform and HWA.
enum class ErrorCode : std::uint32_t {
  kOk = 0,

  // 1000-1999: Config & startup errors
  kConfigNotFound = 1001,
  kConfigParseFailed = 1002,
  kConfigInvalid = 1003,

  // 2000-2999: Arbitration & safety errors
  kRejectedByArbitrator = 2001,
  kVetoedBySafety = 2002,
  kLeaseExpired = 2003,

  // 3000-3999: Workflow & action errors
  kActionNotRegistered = 3001,
  kActionFailed = 3002,
  kActionTimeout = 3003,

  // 4000-4999: Hardware & communication errors
  kTransportUnavailable = 4001,
  kCrcMismatch = 4002,
};

inline const char* ErrorCodeName(ErrorCode code) noexcept {
  switch (code) {
    case ErrorCode::kOk:                   return "OK";
    case ErrorCode::kConfigNotFound:       return "CONFIG_NOT_FOUND";
    case ErrorCode::kConfigParseFailed:    return "CONFIG_PARSE_FAILED";
    case ErrorCode::kConfigInvalid:        return "CONFIG_INVALID";
    case ErrorCode::kRejectedByArbitrator: return "REJECTED_BY_ARBITRATOR";
    case ErrorCode::kVetoedBySafety:       return "VETOED_BY_SAFETY";
    case ErrorCode::kLeaseExpired:         return "LEASE_EXPIRED";
    case ErrorCode::kActionNotRegistered:  return "ACTION_NOT_REGISTERED";
    case ErrorCode::kActionFailed:         return "ACTION_FAILED";
    case ErrorCode::kActionTimeout:        return "ACTION_TIMEOUT";
    case ErrorCode::kTransportUnavailable: return "TRANSPORT_UNAVAILABLE";
    case ErrorCode::kCrcMismatch:          return "CRC_MISMATCH";
  }
  return "UNKNOWN";
}

// Lightweight C++17 Result<T> (drop-in ergonomic equivalent of tl::expected / std::expected).
template <typename T>
class Result {
 public:
  static Result Ok(T value) { return Result(std::move(value)); }
  static Result Err(ErrorCode code, std::string message = "") {
    return Result(code, std::move(message));
  }

  bool ok() const noexcept { return code_ == ErrorCode::kOk && value_.has_value(); }
  explicit operator bool() const noexcept { return ok(); }

  const T& value() const { return *value_; }
  T& value() { return *value_; }
  ErrorCode code() const noexcept { return code_; }
  const std::string& message() const noexcept { return message_; }

 private:
  explicit Result(T value) : code_(ErrorCode::kOk), value_(std::move(value)) {}
  Result(ErrorCode code, std::string message) : code_(code), message_(std::move(message)) {}

  ErrorCode code_;
  std::optional<T> value_;
  std::string message_;
};

template <>
class Result<void> {
 public:
  static Result Ok() { return Result(ErrorCode::kOk, ""); }
  static Result Err(ErrorCode code, std::string message = "") {
    return Result(code, std::move(message));
  }

  bool ok() const noexcept { return code_ == ErrorCode::kOk; }
  explicit operator bool() const noexcept { return ok(); }
  ErrorCode code() const noexcept { return code_; }
  const std::string& message() const noexcept { return message_; }

 private:
  Result(ErrorCode code, std::string message) : code_(code), message_(std::move(message)) {}

  ErrorCode code_;
  std::string message_;
};

}  // namespace cbot::base
