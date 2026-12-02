#include "services/cloud_sync/cloud_sync_service.hpp"

#include <sstream>

#include "cbot/base/runtime/http_client.hpp"

namespace cbot::services {

void CloudSyncService::EnqueueGnssReport(double lat_deg, double lon_deg) {
  // Capture value copies only; never capture pointers to main-thread state.
  pool_.Submit("gnss_report", [lat_deg, lon_deg]() {
    std::ostringstream oss;
    oss << "{\"lat\":" << lat_deg << ",\"lon\":" << lon_deg << "}";
    auto res = base::HttpClient::PostJson("https://cloud.example/location", oss.str());
    return base::BackgroundResult{"gnss_report", res.code(), res.ok() ? "uploaded" : res.message()};
  });
}

void CloudSyncService::EnqueueFileUpload(std::string file_path) {
  pool_.Submit("file_upload", [path = std::move(file_path)]() {
    auto res = base::HttpClient::PostJson("https://cloud.example/upload", "{\"file\":\"" + path + "\"}");
    return base::BackgroundResult{"file_upload", res.code(), path};
  });
}

}  // namespace cbot::services
