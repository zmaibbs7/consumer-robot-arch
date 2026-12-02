#include "services/map/map_service.hpp"

namespace cbot::services {

MapService::MapService() : current_(std::make_shared<MapSnapshot>()) {}

void MapService::PublishSnapshot(std::string map_id, std::string data) {
  auto next = std::make_shared<MapSnapshot>();
  std::lock_guard<std::mutex> lock(mu_);
  next->version = next_version_++;
  next->map_id = std::move(map_id);
  next->serialized_data = std::move(data);
  current_ = std::move(next);
}

std::shared_ptr<const MapSnapshot> MapService::LatestSnapshot() const {
  std::lock_guard<std::mutex> lock(mu_);
  return current_;
}

}  // namespace cbot::services
