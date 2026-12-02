#include "cbot/base/runtime/config_loader.hpp"

#include <fstream>
#include <sstream>
#include <unordered_map>

#if defined(CBOT_HAS_YAML_CPP)
#include <yaml-cpp/yaml.h>
#endif

namespace cbot::base {
namespace {

std::string DirName(const std::string& path) {
  const auto slash = path.find_last_of("/\\");
  return (slash == std::string::npos) ? "." : path.substr(0, slash);
}

bool ParseBool(const std::string& v) {
  return v == "true" || v == "True" || v == "1";
}

void ApplyProductField(const std::string& key, const std::string& val, ProductConfig& cfg) {
  if (key == "sku_id") {
    cfg.sku_id = val;
  } else if (key == "category") {
    cfg.category = val;
  } else if (key == "has_rtk") {
    cfg.has_rtk = ParseBool(val);
  } else if (key == "has_gnss") {
    cfg.has_gnss = ParseBool(val);
  } else if (key == "has_4g") {
    cfg.has_4g = ParseBool(val);
  } else if (key == "has_ble") {
    cfg.has_ble = ParseBool(val);
  } else if (key == "has_rain_sensor") {
    cfg.has_rain_sensor = ParseBool(val);
  } else if (key == "low_battery_dock_pct") {
    cfg.low_battery_dock_pct = std::stoi(val);
  } else if (key == "lease_ttl_ms") {
    cfg.lease_ttl_ms = static_cast<std::uint32_t>(std::stoul(val));
  } else if (key == "default_workflow") {
    cfg.default_workflow = val;
  }
}

#if !defined(CBOT_HAS_YAML_CPP)
std::string Trim(const std::string& s) {
  const auto start = s.find_first_not_of(" \t\r\n");
  if (start == std::string::npos) {
    return "";
  }
  const auto end = s.find_last_not_of(" \t\r\n");
  return s.substr(start, end - start + 1);
}

std::string StripComment(const std::string& s) {
  const auto pos = s.find('#');
  return (pos == std::string::npos) ? s : s.substr(0, pos);
}

Result<std::unordered_map<std::string, std::string>> ReadFlatKeyValues(const std::string& path) {
  std::ifstream ifs(path);
  if (!ifs.is_open()) {
    return Result<std::unordered_map<std::string, std::string>>::Err(
        ErrorCode::kConfigNotFound, "Cannot open config file: " + path);
  }

  std::unordered_map<std::string, std::string> kv;
  std::string line;
  while (std::getline(ifs, line)) {
    const std::string clean = Trim(StripComment(line));
    if (clean.empty()) {
      continue;
    }
    const auto colon = clean.find(':');
    if (colon == std::string::npos) {
      continue;
    }
    const std::string key = Trim(clean.substr(0, colon));
    const std::string val = Trim(clean.substr(colon + 1));
    kv[key] = val;
  }
  return Result<std::unordered_map<std::string, std::string>>::Ok(std::move(kv));
}
#endif

}  // namespace

Result<ProductConfig> ConfigLoader::LoadProductYaml(const std::string& path) {
#if defined(CBOT_HAS_YAML_CPP)
  try {
    YAML::Node node = YAML::LoadFile(path);
    ProductConfig cfg;
    if (node["extends"]) {
      const std::string parent_path = DirName(path) + "/" + node["extends"].as<std::string>();
      auto parent = LoadProductYaml(parent_path);
      if (!parent) {
        return parent;
      }
      cfg = parent.value();
    }
    for (const auto& it : node) {
      const std::string key = it.first.as<std::string>();
      if (key == "extends") {
        continue;
      }
      ApplyProductField(key, it.second.as<std::string>(), cfg);
    }
    return Result<ProductConfig>::Ok(std::move(cfg));
  } catch (const std::exception& e) {
    return Result<ProductConfig>::Err(ErrorCode::kConfigParseFailed, e.what());
  }
#else
  auto kv_res = ReadFlatKeyValues(path);
  if (!kv_res) {
    return Result<ProductConfig>::Err(kv_res.code(), kv_res.message());
  }
  const auto& kv = kv_res.value();
  ProductConfig cfg;
  auto ext_it = kv.find("extends");
  if (ext_it != kv.end() && !ext_it->second.empty()) {
    const std::string parent_path = DirName(path) + "/" + ext_it->second;
    auto parent = LoadProductYaml(parent_path);
    if (!parent) {
      return parent;
    }
    cfg = parent.value();
  }
  for (const auto& pair : kv) {
    if (pair.first == "extends") {
      continue;
    }
    ApplyProductField(pair.first, pair.second, cfg);
  }
  return Result<ProductConfig>::Ok(std::move(cfg));
#endif
}

Result<WorkflowSpec> ConfigLoader::LoadWorkflowYaml(const std::string& path) {
#if defined(CBOT_HAS_YAML_CPP)
  try {
    YAML::Node node = YAML::LoadFile(path);
    WorkflowSpec spec;
    spec.name = node["name"] ? node["name"].as<std::string>() : "unnamed";
    if (node["steps"] && node["steps"].IsSequence()) {
      for (const auto& item : node["steps"]) {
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
    return Result<WorkflowSpec>::Ok(std::move(spec));
  } catch (const std::exception& e) {
    return Result<WorkflowSpec>::Err(ErrorCode::kConfigParseFailed, e.what());
  }
#else
  std::ifstream ifs(path);
  if (!ifs.is_open()) {
    return Result<WorkflowSpec>::Err(ErrorCode::kConfigNotFound,
                                     "Cannot open workflow file: " + path);
  }
  WorkflowSpec spec;
  WorkflowStepSpec* active_step = nullptr;
  std::string line;
  while (std::getline(ifs, line)) {
    const std::string clean = Trim(StripComment(line));
    if (clean.empty() || clean == "steps:") {
      continue;
    }
    if (clean.rfind("- ", 0) == 0) {
      spec.steps.emplace_back();
      active_step = &spec.steps.back();
      const std::string rest = Trim(clean.substr(2));
      const auto colon = rest.find(':');
      if (colon != std::string::npos) {
        const std::string key = Trim(rest.substr(0, colon));
        const std::string val = Trim(rest.substr(colon + 1));
        if (key == "action") {
          active_step->action = val;
        }
      }
      continue;
    }
    const auto colon = clean.find(':');
    if (colon == std::string::npos) {
      continue;
    }
    const std::string key = Trim(clean.substr(0, colon));
    const std::string val = Trim(clean.substr(colon + 1));
    if (active_step == nullptr && key == "name") {
      spec.name = val;
    } else if (active_step != nullptr) {
      if (key == "action") {
        active_step->action = val;
      } else if (key == "timeout_ms") {
        active_step->timeout_ms = std::stoll(val);
      } else if (key == "max_retries") {
        active_step->max_retries = std::stoi(val);
      }
    }
  }
  return Result<WorkflowSpec>::Ok(std::move(spec));
#endif
}

}  // namespace cbot::base
