cmake_minimum_required(VERSION 3.16)
project(middle_platform LANGUAGES CXX)

option(ENABLE_ROS2 "Build with ROS 2 (rclcpp / cbot_msgs)" OFF)
option(BUILD_TESTING "Build unit and smoke tests" ON)

if (NOT COMMAND cbot_apply_compiler_options)
  list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../cmake")
  include(compiler_options)
endif()

find_package(Threads REQUIRED)
find_package(spdlog QUIET)
find_package(yaml-cpp QUIET)
find_package(nlohmann_json QUIET)
find_package(cpr QUIET)

if (ENABLE_ROS2)
  find_package(ament_cmake REQUIRED)
  find_package(rclcpp REQUIRED)
  find_package(cbot_msgs REQUIRED)
endif()

# ---------------------------------------------------------------------------
# 1. base_utils: pure C++17 utilities (NO network, NO thread pool, NO rclcpp)
# ---------------------------------------------------------------------------
add_library(cbot_base_utils STATIC
  base/utils/src/workflow.cpp
)
target_include_directories(cbot_base_utils PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/base/utils/include"
  "${CMAKE_CURRENT_SOURCE_DIR}/base/third_party"
)
cbot_apply_compiler_options(cbot_base_utils)
if (spdlog_FOUND)
  target_link_libraries(cbot_base_utils PUBLIC spdlog::spdlog)
  target_compile_definitions(cbot_base_utils PUBLIC CBOT_HAS_SPDLOG=1)
endif()

# ---------------------------------------------------------------------------
# 2. base_runtime: I/O, ThreadPool+DoneQueue, YAML/JSON, HTTP(cpr)
# ---------------------------------------------------------------------------
add_library(cbot_base_runtime STATIC
  base/runtime/src/thread_pool.cpp
  base/runtime/src/config_loader.cpp
)
target_include_directories(cbot_base_runtime PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/base/runtime/include"
)
target_link_libraries(cbot_base_runtime PUBLIC
  cbot_base_utils
  Threads::Threads
)
cbot_apply_compiler_options(cbot_base_runtime)
if (yaml-cpp_FOUND)
  target_link_libraries(cbot_base_runtime PUBLIC yaml-cpp)
  target_compile_definitions(cbot_base_runtime PUBLIC CBOT_HAS_YAML_CPP=1)
endif()
if (nlohmann_json_FOUND)
  target_link_libraries(cbot_base_runtime PUBLIC nlohmann_json::nlohmann_json)
  target_compile_definitions(cbot_base_runtime PUBLIC CBOT_HAS_NLOHMANN_JSON=1)
endif()
if (cpr_FOUND)
  target_link_libraries(cbot_base_runtime PUBLIC cpr::cpr)
  target_compile_definitions(cbot_base_runtime PUBLIC CBOT_HAS_CPR=1)
endif()

# ---------------------------------------------------------------------------
# 3. cbot_core: pure middle-platform engine (MUST ONLY link cbot_base_utils!)
# ---------------------------------------------------------------------------
add_library(cbot_core STATIC
  src/core/src/state/robot_state.cpp
  src/core/src/engine/brain_engine.cpp
)
target_include_directories(cbot_core PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/src/core/include"
)
target_link_libraries(cbot_core PUBLIC cbot_base_utils)
cbot_apply_compiler_options(cbot_core)

# ---------------------------------------------------------------------------
# 4. modules / adapters / biz / services
# ---------------------------------------------------------------------------
add_library(cbot_modules STATIC
  src/modules/mcu_domain/mcu_domain.cpp
  src/modules/sensors/gnss/gnss_module.cpp
  src/modules/sensors/rtk/rtk_module.cpp
  src/modules/sensors/lidar/lidar_module.cpp
  src/modules/sensors/camera/camera_module.cpp
  src/modules/sensors/rain/rain_module.cpp
)
target_include_directories(cbot_modules PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(cbot_modules PUBLIC cbot_core)
cbot_apply_compiler_options(cbot_modules)

add_library(cbot_adapters STATIC
  src/adapters/hwa/hwa_adapter.cpp
  src/adapters/algo/algo_adapter.cpp
  src/adapters/ble/ble_adapter.cpp
  src/adapters/iot/iot_adapter.cpp
  src/adapters/net_os/net_os_adapter.cpp
  src/adapters/ota_base/ota_base_adapter.cpp
  src/adapters/sim/sim_adapter.cpp
)
target_include_directories(cbot_adapters PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(cbot_adapters PUBLIC cbot_core cbot_base_runtime)
cbot_apply_compiler_options(cbot_adapters)

add_library(cbot_biz STATIC
  src/biz/states/top_states.cpp
  src/biz/actions/action_registry.cpp
  src/biz/common/common_rules.cpp
  src/biz/mower/anti_theft.cpp
)
target_include_directories(cbot_biz PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(cbot_biz PUBLIC cbot_core cbot_modules)
cbot_apply_compiler_options(cbot_biz)

add_library(cbot_services STATIC
  src/services/connectivity/connectivity_service.cpp
  src/services/map/map_service.cpp
  src/services/hmi/hmi_service.cpp
  src/services/cloud_sync/cloud_sync_service.cpp
)
target_include_directories(cbot_services PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(cbot_services PUBLIC cbot_core cbot_base_runtime)
cbot_apply_compiler_options(cbot_services)

# ---------------------------------------------------------------------------
# 5. Executable: middle_platform_node
# ---------------------------------------------------------------------------
add_executable(middle_platform_node
  src/app/main.cpp
)
target_link_libraries(middle_platform_node PRIVATE
  cbot_core
  cbot_modules
  cbot_adapters
  cbot_biz
  cbot_services
  cbot_base_runtime
)
cbot_apply_compiler_options(middle_platform_node)

if (ENABLE_ROS2)
  target_compile_definitions(cbot_adapters PUBLIC CBOT_ENABLE_ROS2=1)
  target_compile_definitions(middle_platform_node PRIVATE CBOT_ENABLE_ROS2=1)
  ament_target_dependencies(cbot_adapters rclcpp cbot_msgs)
  ament_target_dependencies(middle_platform_node rclcpp cbot_msgs)
  install(TARGETS middle_platform_node DESTINATION lib/${PROJECT_NAME})
  install(DIRECTORY configs DESTINATION share/${PROJECT_NAME})
endif()

# ---------------------------------------------------------------------------
# 6. Tests (pure cbot_core unit test + 20ms tick watchdog smoke test)
# ---------------------------------------------------------------------------
if (BUILD_TESTING)
  add_executable(test_core_engine tests/unit/test_core_engine.cpp)
  target_link_libraries(test_core_engine PRIVATE cbot_core)
  cbot_apply_compiler_options(test_core_engine)
  add_test(NAME middle_platform.unit.core_engine COMMAND test_core_engine)

  add_executable(test_tick_watchdog tests/smoke/test_tick_watchdog.cpp)
  target_link_libraries(test_tick_watchdog PRIVATE cbot_core cbot_base_runtime cbot_services)
  cbot_apply_compiler_options(test_tick_watchdog)
  add_test(NAME middle_platform.smoke.tick_watchdog COMMAND test_tick_watchdog)
endif()

if (ENABLE_ROS2)
  ament_package()
endif()
