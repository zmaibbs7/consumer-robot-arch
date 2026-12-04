#pragma once

#include <atomic>
#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "cbot/base/utils/error_code.hpp"

namespace cbot::base {

struct BackgroundResult {
  std::string task_tag;
  ErrorCode code{ErrorCode::kOk};
  std::string detail;
};

// Fixed-size background worker pool backed by BS::thread_pool v4.1.0 + thread-safe DoneQueue.
// Rule: workers ONLY accept value copies / file paths and NEVER touch main-thread state.
// Completed results are drained by main_ros_thread on the next 20ms tick.
class BackgroundPool {
 public:
  explicit BackgroundPool(std::size_t worker_count = 2);
  ~BackgroundPool();

  BackgroundPool(const BackgroundPool&) = delete;
  BackgroundPool& operator=(const BackgroundPool&) = delete;

  void Submit(std::string task_tag, std::function<BackgroundResult()> work);
  std::vector<BackgroundResult> DrainCompleted();
  void WaitAll();
  std::size_t PendingCount() const noexcept;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
  std::mutex done_mu_;
  std::vector<BackgroundResult> done_;
  std::atomic<std::size_t> pending_{0};
};

}  // namespace cbot::base
