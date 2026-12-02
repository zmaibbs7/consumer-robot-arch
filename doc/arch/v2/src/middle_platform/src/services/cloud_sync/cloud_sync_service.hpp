#pragma once

#include <string>

#include "cbot/base/runtime/thread_pool.hpp"

namespace cbot::services {

// Pure background-pool service for log/photo/map uploads and GNSS cloud reporting.
// Never touches main-thread state; results return via BackgroundPool::DoneQueue.
class CloudSyncService {
 public:
  explicit CloudSyncService(base::BackgroundPool& pool) : pool_(pool) {}

  void EnqueueGnssReport(double lat_deg, double lon_deg);
  void EnqueueFileUpload(std::string file_path);

 private:
  base::BackgroundPool& pool_;
};

}  // namespace cbot::services
