#pragma once

#include <string>

#include "cbot/base/utils/error_code.hpp"

#if defined(CBOT_HAS_CPR)
#include <cpr/cpr.h>
#endif

namespace cbot::base {

struct HttpResponse {
  long status_code{0};
  std::string body;
};

// Thin HTTP client placeholder in base/runtime (backed by cpr/libcurl in full builds).
// Used exclusively by services/cloud_sync inside BackgroundPool.
class HttpClient {
 public:
  static Result<HttpResponse> PostJson(const std::string& url, const std::string& body) {
#if defined(CBOT_HAS_CPR)
    auto r = cpr::Post(cpr::Url{url},
                       cpr::Header{{"Content-Type", "application/json"}},
                       cpr::Body{body},
                       cpr::Timeout{5000});
    if (r.error) {
      return Result<HttpResponse>::Err(ErrorCode::kTransportUnavailable, r.error.message);
    }
    return Result<HttpResponse>::Ok(HttpResponse{r.status_code, r.text});
#else
    (void)url;
    (void)body;
    return Result<HttpResponse>::Ok(HttpResponse{200, "{\"ok\":true}"});
#endif
  }
};

}  // namespace cbot::base
