#pragma once

#include <chrono>
#include <cstdint>

namespace cbot::base {

// Unified clock interface so core/biz never directly call steady_clock or rclcpp::Clock.
// In ROS 2 mode, app/ injects a RosClockAdapter wrapping node->now() (free use_sim_time support).
class IClock {
 public:
  virtual ~IClock() = default;
  virtual std::int64_t NowMs() const noexcept = 0;
};

class SystemMonotonicClock final : public IClock {
 public:
  std::int64_t NowMs() const noexcept override {
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
  }
};

class FakeClock final : public IClock {
 public:
  explicit FakeClock(std::int64_t start_ms = 0) : now_ms_(start_ms) {}
  std::int64_t NowMs() const noexcept override { return now_ms_; }
  void AdvanceMs(std::int64_t delta_ms) noexcept { now_ms_ += delta_ms; }
  void SetMs(std::int64_t ms) noexcept { now_ms_ = ms; }

 private:
  std::int64_t now_ms_;
};

// Lightweight logical deadline helper driven purely by IClock.
class DeadlineTimer {
 public:
  void Start(const IClock& clock, std::int64_t duration_ms) noexcept {
    deadline_ms_ = clock.NowMs() + duration_ms;
    active_ = true;
  }

  void Cancel() noexcept { active_ = false; }
  bool IsActive() const noexcept { return active_; }

  bool Expired(const IClock& clock) const noexcept {
    return active_ && clock.NowMs() >= deadline_ms_;
  }

  std::int64_t RemainingMs(const IClock& clock) const noexcept {
    if (!active_) {
      return 0;
    }
    const auto diff = deadline_ms_ - clock.NowMs();
    return diff > 0 ? diff : 0;
  }

 private:
  std::int64_t deadline_ms_{0};
  bool active_{false};
};

}  // namespace cbot::base
