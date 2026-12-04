#pragma once

#include <string>

#include "cbot/base/utils/error_code.hpp"

namespace cbot::base {

// Crash-safe atomic file persistence (write temp -> fsync -> rename -> fsync parent dir).
class AtomicFile {
 public:
  static Result<void> WriteText(const std::string& path, const std::string& content);
  static Result<std::string> ReadText(const std::string& path);
};

}  // namespace cbot::base
