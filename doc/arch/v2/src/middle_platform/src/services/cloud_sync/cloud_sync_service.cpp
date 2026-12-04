#include "services/cloud_sync/cloud_sync_service.hpp"

#include "cbot/base/runtime/http_client.hpp"
#include "cbot/base/runtime/json_codec.hpp"

namespace cbot::services {

void CloudSyncService::EnqueueGnssReport(double lat_deg, double lon_deg) {
  const std::string endpoint = endpoint_url_;
  pool_.Submit("gnss_report", [endpoint, lat_deg, lon_deg]() {
    base::Json body = {{"lat", lat_deg}, {"lon", lon_deg}};
    if (endpoint.empty()) {
      return base::BackgroundResult{"gnss_report", base::ErrorCode::kOk, body.dump()};
    }
    auto res = base::HttpClient::PostJson(endpoint, "/location", body.dump());
    if (!res) {
      return base::BackgroundResult{"gnss_report", res.error().code, res.error().message};
    }
    return base::BackgroundResult{"gnss_report", base::ErrorCode::kOk,
                                  "status=" + std::to_string(res->status_code)};
  });
}

void CloudSyncService::EnqueueFileUpload(std::string file_path) {
  const std::string endpoint = endpoint_url_;
  pool_.Submit("file_upload", [endpoint, path = std::move(file_path)]() {
    base::Json body = {{"file", path}};
    if (endpoint.empty()) {
      return base::BackgroundResult{"file_upload", base::ErrorCode::kOk, path};
    }
    auto res = base::HttpClient::PostJson(endpoint, "/upload", body.dump());
    if (!res) {
      return base::BackgroundResult{"file_upload", res.error().code, res.error().message};
    }
    return base::BackgroundResult{"file_upload", base::ErrorCode::kOk, path};
  });
}

}  // namespace cbot::services
