#pragma once

#include <cstdint>
#include <string>

#include "cbot/base/utils/error_code.hpp"
#include "cbot/base/utils/workflow.hpp"

namespace cbot::base {

struct ProductConfig {
  std::string sku_id{"unknown"};
  std::string category{"mower"};
  bool has_rtk{false};
  bool has_gnss{false};
  bool has_4g{false};
  bool has_ble{false};
  bool has_rain_sensor{false};
  int low_battery_dock_pct{15};
  std::uint32_t lease_ttl_ms{300};
  std::string default_workflow;
};

// Loads product YAML (with single-level `extends:` inheritance) and workflow YAML.
// Uses yaml-cpp when CBOT_HAS_YAML_CPP=1, otherwise falls back to a minimal C++17 parser.
class ConfigLoader {
 public:
  static Result<ProductConfig> LoadProductYaml(const std::string& path);
  static Result<WorkflowSpec> LoadWorkflowYaml(const std::string& path);
};

}  // namespace cbot::base
