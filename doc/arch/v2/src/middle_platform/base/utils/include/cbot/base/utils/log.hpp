#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include <spdlog/async.h>
#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

namespace cbot::base {

// Thin logging facade over spdlog (async + rotating file sink).
// Avoids synchronous Flash writes / /rosout stalls on the 20ms main thread and keeps
// src/core decoupled from rclcpp headers.
class Logger {
 public:
  static void Init(const std::string& app_name,
                   const std::string& log_file = "",
                   std::size_t max_file_bytes = 10 * 1024 * 1024,
                   std::size_t max_files = 5,
                   spdlog::level::level_enum level = spdlog::level::info) {
    if (!spdlog::thread_pool()) {
      spdlog::init_thread_pool(4096, 1);
    }

    std::vector<spdlog::sink_ptr> sinks;
    sinks.push_back(std::make_shared<spdlog::sinks::stdout_color_sink_mt>());
    if (!log_file.empty()) {
      sinks.push_back(std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
          log_file, max_file_bytes, max_files));
    }

    auto logger = std::make_shared<spdlog::async_logger>(
        app_name, sinks.begin(), sinks.end(), spdlog::thread_pool(),
        spdlog::async_overflow_policy::overrun_oldest);
    logger->set_level(level);
    logger->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] [%n] %v");
    spdlog::set_default_logger(logger);
  }

  static void Flush() {
    if (auto logger = spdlog::default_logger()) {
      logger->flush();
    }
  }
};

}  // namespace cbot::base

#define CBOT_LOG_DEBUG(tag, fmt_str, ...) spdlog::debug("[" tag "] " fmt_str, ##__VA_ARGS__)
#define CBOT_LOG_INFO(tag, fmt_str, ...)  spdlog::info("[" tag "] " fmt_str, ##__VA_ARGS__)
#define CBOT_LOG_WARN(tag, fmt_str, ...)  spdlog::warn("[" tag "] " fmt_str, ##__VA_ARGS__)
#define CBOT_LOG_ERROR(tag, fmt_str, ...) spdlog::error("[" tag "] " fmt_str, ##__VA_ARGS__)
