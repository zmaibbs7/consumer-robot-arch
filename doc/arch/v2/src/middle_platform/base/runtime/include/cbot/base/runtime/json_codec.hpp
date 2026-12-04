#pragma once

#include <string>

#include <nlohmann/json.hpp>

#include "cbot/base/utils/error_code.hpp"

namespace cbot::base {

using Json = nlohmann::json;

// JSON helper facade backed by vendored nlohmann/json v3.11.3.
class JsonCodec {
 public:
  static Result<Json> Parse(const std::string& raw);
  static Result<std::string> ValidateRawJson(const std::string& raw);
  static Result<Json> LoadFile(const std::string& path);
  static Result<void> SaveFileAtomic(const std::string& path, const Json& value, int indent = 2);

  template <typename T>
  static T GetOr(const Json& obj, const std::string& key, T default_val) {
    if (!obj.is_object() || !obj.contains(key) || obj.at(key).is_null()) {
      return default_val;
    }
    try {
      return obj.at(key).get<T>();
    } catch (...) {
      return default_val;
    }
  }
};

}  // namespace cbot::base
