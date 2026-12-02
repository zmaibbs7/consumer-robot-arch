#include "cbot/base/runtime/thread_pool.hpp"

#include <algorithm>

namespace cbot::base {

BackgroundPool::BackgroundPool(std::size_t worker_count) {
  const std::size_t count = std::max<std::size_t>(1, worker_count);
  workers_.reserve(count);
  for (std::size_t i = 0; i < count; ++i) {
    workers_.emplace_back(&BackgroundPool::WorkerLoop, this);
  }
}

BackgroundPool::~BackgroundPool() {
  {
    std::lock_guard<std::mutex> lock(task_mu_);
    stopping_ = true;
  }
  task_cv_.notify_all();
  for (auto& w : workers_) {
    if (w.joinable()) {
      w.join();
    }
  }
}

void BackgroundPool::Submit(std::string task_tag, std::function<BackgroundResult()> work) {
  {
    std::lock_guard<std::mutex> lock(task_mu_);
    if (stopping_) {
      return;
    }
    tasks_.emplace(std::move(task_tag), std::move(work));
  }
  task_cv_.notify_one();
}

std::vector<BackgroundResult> BackgroundPool::DrainCompleted() {
  std::vector<BackgroundResult> out;
  std::lock_guard<std::mutex> lock(done_mu_);
  out.swap(done_);
  return out;
}

void BackgroundPool::WorkerLoop() {
  while (true) {
    std::pair<std::string, std::function<BackgroundResult()>> job;
    {
      std::unique_lock<std::mutex> lock(task_mu_);
      task_cv_.wait(lock, [this]() { return stopping_ || !tasks_.empty(); });
      if (stopping_ && tasks_.empty()) {
        return;
      }
      job = std::move(tasks_.front());
      tasks_.pop();
    }

    BackgroundResult res = job.second ? job.second() : BackgroundResult{job.first, ErrorCode::kOk, ""};
    if (res.task_tag.empty()) {
      res.task_tag = job.first;
    }

    std::lock_guard<std::mutex> lock(done_mu_);
    done_.push_back(std::move(res));
  }
}

}  // namespace cbot::base
