cmake_minimum_required(VERSION 3.16)
project(hwa LANGUAGES CXX)

option(ENABLE_ROS2 "Build with ROS 2 (rclcpp / cbot_msgs)" OFF)
option(BUILD_TESTING "Build unit tests" ON)

if (NOT COMMAND cbot_apply_compiler_options)
  list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../cmake")
  include(compiler_options)
endif()

find_package(Threads REQUIRED)
if (ENABLE_ROS2)
  find_package(ament_cmake REQUIRED)
  find_package(rclcpp REQUIRED)
  find_package(cbot_msgs REQUIRED)
endif()

add_library(hwa_core STATIC
  src/transport/uart_usb/uart_usb_transport.cpp
  src/transport/ros2_mock/ros2_mock_transport.cpp
  src/core/mcu_passthrough/mcu_passthrough.cpp
  src/core/time_sync/time_sync.cpp
  src/core/imu_odom/imu_odom.cpp
  src/core/motion_arbiter/motion_arbiter.cpp
  src/core/link_guard/link_guard.cpp
  src/ipc/hwa_ipc.cpp
)
target_include_directories(hwa_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(hwa_core PUBLIC Threads::Threads)
cbot_apply_compiler_options(hwa_core)

add_executable(hwa_node src/app/main.cpp)
target_link_libraries(hwa_node PRIVATE hwa_core)
cbot_apply_compiler_options(hwa_node)

if (ENABLE_ROS2)
  target_compile_definitions(hwa_core PUBLIC HWA_ENABLE_ROS2=1)
  target_compile_definitions(hwa_node PRIVATE HWA_ENABLE_ROS2=1)
  ament_target_dependencies(hwa_core rclcpp cbot_msgs)
  ament_target_dependencies(hwa_node rclcpp cbot_msgs)
  install(TARGETS hwa_node DESTINATION lib/${PROJECT_NAME})
endif()

if (BUILD_TESTING)
  add_executable(test_motion_arbiter tests/test_motion_arbiter.cpp)
  target_link_libraries(test_motion_arbiter PRIVATE hwa_core)
  cbot_apply_compiler_options(test_motion_arbiter)
  add_test(NAME hwa.unit.motion_arbiter COMMAND test_motion_arbiter)
endif()

if (ENABLE_ROS2)
  ament_package()
endif()
