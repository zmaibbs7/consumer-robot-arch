#pragma once

#include <condition_variable>
#include <cstddef>
#include <functional>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <vector>

#include "cbot/base/utils/error_code.hpp"

namespace cbot::base {

struct BackgroundResult {
  std::string task_tag;
  ErrorCode code{ErrorCode::kOk};
  std::string detail;
};

// Fixed-size background worker pool with a thread-safe DoneQueue.
// Rule: background workers ONLY accept value copies / file paths and NEVER touch main-thread state.
// Completed results are pushed into DoneQueue and drained by main_ros_thread on the next 20ms tick.
class BackgroundPool {
 public:
  explicit BackgroundPool(std::size_t worker_count = 2);
  ~BackgroundPool();

  BackgroundPool(const BackgroundPool&) = delete;
  BackgroundPool& operator=(const BackgroundPool&) = delete;

  void Submit(std::string task_tag, std::function<BackgroundResult()> work);
  std::vector<BackgroundResult> DrainCompleted();

 private:
  void WorkerLoop();

  std::vector<std::thread> workers_;
  std::mutex task_mu_;
  std::condition_variable task_cv_;
  std::queue<std::pair<std::string, std::function<BackgroundResult()>>> tasks_;
  bool stopping_{false};

  std::mutex done_mu_;
  std::vector<BackgroundResult> done_;
};

}  // namespace cbot::base
