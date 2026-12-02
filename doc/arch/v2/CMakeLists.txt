cmake_minimum_required(VERSION 3.16)
project(consumer_robot_arch_v2 LANGUAGES CXX)

option(ENABLE_ROS2 "Build with ROS 2 (rclcpp / ament_cmake / cbot_msgs)" OFF)
option(BUILD_TESTING "Build unit and smoke tests" ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(compiler_options)

if (BUILD_TESTING)
  enable_testing()
endif()

if (ENABLE_ROS2)
  add_subdirectory(cbot_msgs)
endif()

add_subdirectory(hwa)
add_subdirectory(middle_platform)
