#pragma once

#include <string>

#include "cbot/base/utils/error_code.hpp"

namespace cbot::base {

struct HttpResponse {
  int status_code{0};
  std::string body;
};

struct HttpOptions {
  int connect_timeout_sec{3};
  int read_timeout_sec{5};
  int write_timeout_sec{5};
  bool verify_ssl{true};
};

// Lightweight HTTP/HTTPS client backed by vendored yhirose/cpp-httplib v0.18.3 + OpenSSL.
// Header intentionally hides httplib.h to keep downstream compile times fast.
// Intended for BackgroundPool (services/cloud_sync); NEVER call on main_ros_thread.
class HttpClient {
 public:
  static Result<HttpResponse> Get(const std::string& base_url,
                                  const std::string& path,
                                  const HttpOptions& opts = {});

  static Result<HttpResponse> PostJson(const std::string& base_url,
                                       const std::string& path,
                                       const std::string& json_body,
                                       const HttpOptions& opts = {});
};

}  // namespace cbot::base
