#include "cbot/base/runtime/config_loader.hpp"

#include <exception>
#include <yaml-cpp/yaml.h>

namespace cbot::base {
namespace {

constexpr int kMaxExtendsDepth = 8;

std::string DirName(const std::string& path) {
  const auto slash = path.find_last_of("/\\");
  return (slash == std::string::npos) ? "." : path.substr(0, slash);
}

Result<ProductConfig> LoadProductImpl(const std::string& path, int depth) {
  if (depth > kMaxExtendsDepth) {
    return Err(ErrorCode::kConfigInvalid, "YAML extends cycle/depth limit exceeded: " + path);
  }
  try {
    YAML::Node node = YAML::LoadFile(path);
    if (!node || !node.IsMap()) {
      return Err(ErrorCode::kConfigInvalid, "Expected YAML mapping in " + path);
    }

    ProductConfig cfg;
    if (node["extends"]) {
      const std::string parent_path = DirName(path) + "/" + node["extends"].as<std::string>();
      auto parent = LoadProductImpl(parent_path, depth + 1);
      if (!parent) {
        return parent;
      }
      cfg = *parent;
    }

    if (node["sku_id"]) cfg.sku_id = node["sku_id"].as<std::string>();
    if (node["category"]) cfg.category = node["category"].as<std::string>();
    if (node["has_rtk"]) cfg.has_rtk = node["has_rtk"].as<bool>();
    if (node["has_gnss"]) cfg.has_gnss = node["has_gnss"].as<bool>();
    if (node["has_4g"]) cfg.has_4g = node["has_4g"].as<bool>();
    if (node["has_ble"]) cfg.has_ble = node["has_ble"].as<bool>();
    if (node["has_rain_sensor"]) cfg.has_rain_sensor = node["has_rain_sensor"].as<bool>();
    if (node["low_battery_dock_pct"]) cfg.low_battery_dock_pct = node["low_battery_dock_pct"].as<int>();
    if (node["lease_ttl_ms"]) cfg.lease_ttl_ms = node["lease_ttl_ms"].as<std::uint32_t>();
    if (node["default_workflow"]) cfg.default_workflow = node["default_workflow"].as<std::string>();

    return Ok(std::move(cfg));
  } catch (const YAML::BadFile& e) {
    return Err(ErrorCode::kConfigNotFound, e.what());
  } catch (const std::exception& e) {
    return Err(ErrorCode::kConfigParseFailed, e.what());
  }
}

}  // namespace

Result<ProductConfig> ConfigLoader::LoadProductYaml(const std::string& path) {
  return LoadProductImpl(path, 0);
}

Result<WorkflowSpec> ConfigLoader::LoadWorkflowYaml(const std::string& path) {
  try {
    YAML::Node node = YAML::LoadFile(path);
    if (!node || !node.IsMap()) {
      return Err(ErrorCode::kConfigInvalid, "Expected YAML mapping in " + path);
    }
    WorkflowSpec spec;
    spec.name = node["name"] ? node["name"].as<std::string>() : "unnamed";
    if (node["steps"] && node["steps"].IsSequence()) {
      for (const auto& item : node["steps"]) {
        if (!item["action"]) {
          return Err(ErrorCode::kConfigInvalid, "Workflow step missing required field 'action'");
        }
        WorkflowStepSpec step;
        step.action = item["action"].as<std::string>();
        if (item["timeout_ms"]) {
          step.timeout_ms = item["timeout_ms"].as<std::int64_t>();
        }
        if (item["max_retries"]) {
          step.max_retries = item["max_retries"].as<int>();
        }
        spec.steps.push_back(std::move(step));
      }
    }
    return Ok(std::move(spec));
  } catch (const YAML::BadFile& e) {
    return Err(ErrorCode::kConfigNotFound, e.what());
  } catch (const std::exception& e) {
    return Err(ErrorCode::kConfigParseFailed, e.what());
  }
}

}  // namespace cbot::base
