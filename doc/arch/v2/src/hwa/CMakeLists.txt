cmake_minimum_required(VERSION 3.16)
project(hwa LANGUAGES CXX)

if(NOT CMAKE_CXX_STANDARD)
  set(CMAKE_CXX_STANDARD 17)
endif()
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(geometry_msgs REQUIRED)
find_package(cbot_msgs REQUIRED)
find_package(Threads REQUIRED)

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
target_compile_options(hwa_core PRIVATE -Wall -Wextra -Werror)
target_link_libraries(hwa_core PUBLIC Threads::Threads)

add_executable(hwa_node src/app/main.cpp)
target_compile_options(hwa_node PRIVATE -Wall -Wextra -Werror)
target_link_libraries(hwa_node hwa_core)
ament_target_dependencies(hwa_node rclcpp geometry_msgs cbot_msgs)

install(TARGETS hwa_node
  DESTINATION lib/${PROJECT_NAME}
)

if(BUILD_TESTING)
  find_package(ament_cmake_gtest REQUIRED)
  ament_add_gtest(test_motion_arbiter tests/test_motion_arbiter.cpp)
  if(TARGET test_motion_arbiter)
    target_compile_options(test_motion_arbiter PRIVATE -Wall -Wextra -Werror)
    target_link_libraries(test_motion_arbiter hwa_core)
  endif()
endif()

ament_package()
