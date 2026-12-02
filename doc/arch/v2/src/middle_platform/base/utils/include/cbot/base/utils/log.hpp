#pragma once

#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#if defined(CBOT_HAS_SPDLOG)
#include <spdlog/async.h>
#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>
#endif

namespace cbot::base {

enum class LogLevel {
  kDebug = 0,
  kInfo = 1,
  kWarn = 2,
  kError = 3,
};

class Logger {
 public:
  static void Init(const std::string& app_name,
                   const std::string& log_file = "",
                   std::size_t max_file_bytes = 10 * 1024 * 1024,
                   std::size_t max_files = 5) {
#if defined(CBOT_HAS_SPDLOG)
    spdlog::init_thread_pool(4096, 1);
    std::vector<spdlog::sink_ptr> sinks;
    sinks.push_back(std::make_shared<spdlog::sinks::stdout_color_sink_mt>());
    if (!log_file.empty()) {
      sinks.push_back(std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
          log_file, max_file_bytes, max_files));
    }
    auto logger = std::make_shared<spdlog::async_logger>(
        app_name, sinks.begin(), sinks.end(), spdlog::thread_pool(),
        spdlog::async_overflow_policy::overrun_oldest);
    spdlog::set_default_logger(logger);
    spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] [%n] %v");
#else
    (void)log_file;
    (void)max_file_bytes;
    (void)max_files;
    AppName() = app_name;
#endif
  }

  static void Log(LogLevel level, const char* tag, const std::string& msg) {
#if defined(CBOT_HAS_SPDLOG)
    switch (level) {
      case LogLevel::kDebug:
        spdlog::debug("[{}] {}", tag, msg);
        break;
      case LogLevel::kInfo:
        spdlog::info("[{}] {}", tag, msg);
        break;
      case LogLevel::kWarn:
        spdlog::warn("[{}] {}", tag, msg);
        break;
      case LogLevel::kError:
        spdlog::error("[{}] {}", tag, msg);
        break;
    }
#else
    static std::mutex mu;
    std::lock_guard<std::mutex> lock(mu);
    const char* lv = "INFO";
    switch (level) {
      case LogLevel::kDebug: lv = "DEBUG"; break;
      case LogLevel::kInfo:  lv = "INFO";  break;
      case LogLevel::kWarn:  lv = "WARN";  break;
      case LogLevel::kError: lv = "ERROR"; break;
    }
    std::ostream& out = (level >= LogLevel::kWarn) ? std::cerr : std::cout;
    out << "[" << lv << "] [" << AppName() << ":" << tag << "] " << msg << "\n";
#endif
  }

 private:
  static std::string& AppName() {
    static std::string name = "cbot";
    return name;
  }
};

}  // namespace cbot::base

#define CBOT_LOG_STREAM(level, tag, expr)                    \
  do {                                                       \
    std::ostringstream cbot_log_oss_;                        \
    cbot_log_oss_ << expr;                                   \
    ::cbot::base::Logger::Log(level, tag, cbot_log_oss_.str()); \
  } while (0)

#define CBOT_LOG_DEBUG(tag, expr) CBOT_LOG_STREAM(::cbot::base::LogLevel::kDebug, tag, expr)
#define CBOT_LOG_INFO(tag, expr)  CBOT_LOG_STREAM(::cbot::base::LogLevel::kInfo,  tag, expr)
#define CBOT_LOG_WARN(tag, expr)  CBOT_LOG_STREAM(::cbot::base::LogLevel::kWarn,  tag, expr)
#define CBOT_LOG_ERROR(tag, expr) CBOT_LOG_STREAM(::cbot::base::LogLevel::kError, tag, expr)
