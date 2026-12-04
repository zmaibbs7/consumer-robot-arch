#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include <tl/expected.hpp>

namespace cbot::base {

// Unified segmented error codes across middle-platform and HWA.
enum class ErrorCode : std::uint32_t {
  kOk = 0,

  // 1000-1999: Config & persistence errors
  kConfigNotFound = 1001,
  kConfigParseFailed = 1002,
  kConfigInvalid = 1003,
  kIoError = 1004,

  // 2000-2999: Arbitration & safety errors
  kRejectedByArbitrator = 2001,
  kVetoedBySafety = 2002,
  kLeaseExpired = 2003,

  // 3000-3999: Workflow & action errors
  kActionNotRegistered = 3001,
  kActionFailed = 3002,
  kActionTimeout = 3003,

  // 4000-4999: Hardware & network errors
  kTransportUnavailable = 4001,
  kCrcMismatch = 4002,
  kHttpError = 4003,
};

// Exhaustive switch (enforced by -Wall -Werror) for sparse segmented error codes (>128).
inline std::string_view ErrorCodeName(ErrorCode code) noexcept {
  switch (code) {
    case ErrorCode::kOk:                   return "kOk";
    case ErrorCode::kConfigNotFound:       return "kConfigNotFound";
    case ErrorCode::kConfigParseFailed:    return "kConfigParseFailed";
    case ErrorCode::kConfigInvalid:        return "kConfigInvalid";
    case ErrorCode::kIoError:              return "kIoError";
    case ErrorCode::kRejectedByArbitrator: return "kRejectedByArbitrator";
    case ErrorCode::kVetoedBySafety:       return "kVetoedBySafety";
    case ErrorCode::kLeaseExpired:         return "kLeaseExpired";
    case ErrorCode::kActionNotRegistered:  return "kActionNotRegistered";
    case ErrorCode::kActionFailed:         return "kActionFailed";
    case ErrorCode::kActionTimeout:        return "kActionTimeout";
    case ErrorCode::kTransportUnavailable: return "kTransportUnavailable";
    case ErrorCode::kCrcMismatch:          return "kCrcMismatch";
    case ErrorCode::kHttpError:            return "kHttpError";
  }
  return "Unknown";
}

struct Error {
  ErrorCode code{ErrorCode::kOk};
  std::string message;
};

// Standard C++17 Result<T> backed by tl::expected v1.1.0 (future drop-in for std::expected).
template <typename T>
using Result = tl::expected<T, Error>;

template <typename T>
inline Result<T> Ok(T value) {
  return Result<T>(std::move(value));
}

inline Result<void> Ok() {
  return Result<void>();
}

inline tl::unexpected<Error> Err(ErrorCode code, std::string message = "") {
  return tl::make_unexpected(Error{code, std::move(message)});
}

}  // namespace cbot::base
