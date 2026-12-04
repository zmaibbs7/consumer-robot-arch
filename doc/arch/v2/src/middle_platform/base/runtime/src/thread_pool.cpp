#include "cbot/base/runtime/thread_pool.hpp"

#include <algorithm>
#include <exception>

#include <BS/BS_thread_pool.hpp>

namespace cbot::base {

struct BackgroundPool::Impl {
  explicit Impl(std::size_t count) : pool(static_cast<BS::concurrency_t>(count)) {}
  BS::thread_pool pool;
};

BackgroundPool::BackgroundPool(std::size_t worker_count)
    : impl_(std::make_unique<Impl>(std::max<std::size_t>(1, worker_count))) {}

BackgroundPool::~BackgroundPool() {
  WaitAll();
}

void BackgroundPool::Submit(std::string task_tag, std::function<BackgroundResult()> work) {
  pending_.fetch_add(1, std::memory_order_relaxed);
  impl_->pool.detach_task([this, tag = std::move(task_tag), fn = std::move(work)]() mutable {
    BackgroundResult res;
    try {
      res = fn ? fn() : BackgroundResult{tag, ErrorCode::kOk, ""};
    } catch (const std::exception& e) {
      res = BackgroundResult{tag, ErrorCode::kIoError, e.what()};
    } catch (...) {
      res = BackgroundResult{tag, ErrorCode::kIoError, "unknown background exception"};
    }
    if (res.task_tag.empty()) {
      res.task_tag = std::move(tag);
    }
    {
      std::lock_guard<std::mutex> lock(done_mu_);
      done_.push_back(std::move(res));
    }
    pending_.fetch_sub(1, std::memory_order_relaxed);
  });
}

std::vector<BackgroundResult> BackgroundPool::DrainCompleted() {
  std::vector<BackgroundResult> out;
  std::lock_guard<std::mutex> lock(done_mu_);
  out.swap(done_);
  return out;
}

void BackgroundPool::WaitAll() {
  if (impl_) {
    impl_->pool.wait();
  }
}

std::size_t BackgroundPool::PendingCount() const noexcept {
  return pending_.load(std::memory_order_relaxed);
}

}  // namespace cbot::base
