#include <gtest/gtest.h>

#include "hwa/motion_arbiter.hpp"

TEST(MotionArbiterTest, BlocksVelocityInIdleAndEnforcesLeaseExpiry) {
  using namespace hwa;

  MotionArbiter arbiter;

  // 1. Default IDLE rejects algorithm cmd_vel and outputs stop.
  arbiter.OnVelocityCmd({VelocitySource::kAlgorithmNav, 0.8, 0.2}, 100);
  auto v0 = arbiter.Evaluate(100);
  EXPECT_TRUE(v0.should_stop);
  EXPECT_DOUBLE_EQ(v0.linear_mps, 0.0);
  EXPECT_DOUBLE_EQ(v0.angular_rps, 0.0);

  // 2. Grant NAV_CTRL lease with 300ms TTL -> algorithm direct cmd_vel passes through.
  arbiter.OnLeaseUpdate({ControlMode::kNavCtrl, 1, 300}, 100);
  arbiter.OnVelocityCmd({VelocitySource::kAlgorithmNav, 0.6, -0.1}, 120);
  // Middle-platform velocity ignored while in NAV_CTRL.
  arbiter.OnVelocityCmd({VelocitySource::kMiddlePlatform, 1.5, 0.0}, 130);

  auto v1 = arbiter.Evaluate(350);
  EXPECT_FALSE(v1.should_stop);
  EXPECT_DOUBLE_EQ(v1.linear_mps, 0.6);
  EXPECT_DOUBLE_EQ(v1.angular_rps, -0.1);

  // 3. Lease expires at t=400ms -> automatic IDLE + zero-speed stop!
  auto v2 = arbiter.Evaluate(401);
  EXPECT_TRUE(v2.should_stop);
  EXPECT_DOUBLE_EQ(v2.linear_mps, 0.0);
  EXPECT_DOUBLE_EQ(v2.angular_rps, 0.0);
  EXPECT_EQ(arbiter.ActiveMode(), ControlMode::kIdle);

  // 4. Subsequent stray algorithm cmd_vel after expiry is strictly blocked.
  arbiter.OnVelocityCmd({VelocitySource::kAlgorithmNav, 0.9, 0.0}, 420);
  auto v3 = arbiter.Evaluate(420);
  EXPECT_TRUE(v3.should_stop);
  EXPECT_DOUBLE_EQ(v3.linear_mps, 0.0);
}
