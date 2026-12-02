#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>

namespace cbot::services {

struct MapSnapshot {
  std::uint64_t version{0};
  std::string map_id;
  std::string serialized_data;
};

// Provides immutable versioned map snapshots so query_parse_thread serves high-rate GET
// without locking or blocking main_ros_thread.
class MapService {
 public:
  MapService();

  void PublishSnapshot(std::string map_id, std::string data);
  std::shared_ptr<const MapSnapshot> LatestSnapshot() const;

 private:
  mutable std::mutex mu_;
  std::uint64_t next_version_{1};
  std::shared_ptr<const MapSnapshot> current_;
};

}  // namespace cbot::services
