cmake_minimum_required(VERSION 3.16)
project(middle_platform LANGUAGES CXX)

if(NOT CMAKE_CXX_STANDARD)
  set(CMAKE_CXX_STANDARD 17)
endif()
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(ament_cmake REQUIRED)
find_package(ament_index_cpp REQUIRED)
find_package(rclcpp REQUIRED)
find_package(cbot_msgs REQUIRED)
find_package(Threads REQUIRED)
find_package(spdlog REQUIRED)
find_package(yaml-cpp REQUIRED)
find_package(OpenSSL REQUIRED)

# ---------------------------------------------------------------------------
# 1. base_utils: pure C++17 utilities (spdlog, magic_enum, tl::expected, clock, HFSM, workflow)
#    STRICTLY zero network, zero thread pool, zero rclcpp!
# ---------------------------------------------------------------------------
add_library(cbot_base_utils STATIC
  base/utils/src/workflow.cpp
)
target_include_directories(cbot_base_utils PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/base/utils/include"
)
target_include_directories(cbot_base_utils SYSTEM PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/base/third_party"
)
target_compile_options(cbot_base_utils PRIVATE -Wall -Wextra -Werror)
target_link_libraries(cbot_base_utils PUBLIC spdlog::spdlog)

# ---------------------------------------------------------------------------
# 2. base_runtime: BS::thread_pool+DoneQueue, nlohmann/json, yaml-cpp, cpp-httplib+OpenSSL, AtomicFile
# ---------------------------------------------------------------------------
add_library(cbot_base_runtime STATIC
  base/runtime/src/thread_pool.cpp
  base/runtime/src/atomic_file.cpp
  base/runtime/src/json_codec.cpp
  base/runtime/src/config_loader.cpp
  base/runtime/src/http_client.cpp
)
target_include_directories(cbot_base_runtime PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/base/runtime/include"
)
target_compile_options(cbot_base_runtime PRIVATE -Wall -Wextra -Werror)
target_compile_definitions(cbot_base_runtime PUBLIC CPPHTTPLIB_OPENSSL_SUPPORT=1)
target_link_libraries(cbot_base_runtime PUBLIC
  cbot_base_utils
  yaml-cpp
  OpenSSL::SSL
  OpenSSL::Crypto
  Threads::Threads
)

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
target_compile_options(cbot_core PRIVATE -Wall -Wextra -Werror)
target_link_libraries(cbot_core PUBLIC cbot_base_utils)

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
target_compile_options(cbot_modules PRIVATE -Wall -Wextra -Werror)
target_link_libraries(cbot_modules PUBLIC cbot_core)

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
target_compile_options(cbot_adapters PRIVATE -Wall -Wextra -Werror)
target_link_libraries(cbot_adapters PUBLIC cbot_core cbot_base_runtime)
ament_target_dependencies(cbot_adapters PUBLIC rclcpp cbot_msgs)

add_library(cbot_biz STATIC
  src/biz/states/top_states.cpp
  src/biz/actions/action_registry.cpp
  src/biz/common/common_rules.cpp
  src/biz/mower/anti_theft.cpp
)
target_include_directories(cbot_biz PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_options(cbot_biz PRIVATE -Wall -Wextra -Werror)
target_link_libraries(cbot_biz PUBLIC cbot_core cbot_modules)

add_library(cbot_services STATIC
  src/services/connectivity/connectivity_service.cpp
  src/services/map/map_service.cpp
  src/services/hmi/hmi_service.cpp
  src/services/cloud_sync/cloud_sync_service.cpp
)
target_include_directories(cbot_services PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_options(cbot_services PRIVATE -Wall -Wextra -Werror)
target_link_libraries(cbot_services PUBLIC cbot_core cbot_base_runtime)

# ---------------------------------------------------------------------------
# 5. Executable: middle_platform_node
# ---------------------------------------------------------------------------
add_executable(middle_platform_node src/app/main.cpp)
target_compile_options(middle_platform_node PRIVATE -Wall -Wextra -Werror)
target_link_libraries(middle_platform_node
  cbot_core
  cbot_modules
  cbot_adapters
  cbot_biz
  cbot_services
  cbot_base_runtime
)
ament_target_dependencies(middle_platform_node rclcpp ament_index_cpp cbot_msgs)

install(TARGETS middle_platform_node
  DESTINATION lib/${PROJECT_NAME}
)
install(DIRECTORY configs
  DESTINATION share/${PROJECT_NAME}
)

# ---------------------------------------------------------------------------
# 6. ROS 2 GTest suites (colcon test)
# ---------------------------------------------------------------------------
if(BUILD_TESTING)
  find_package(ament_cmake_gtest REQUIRED)

  # Base library comprehensive unit tests (utils + runtime + live local HTTP test).
  ament_add_gtest(test_base tests/unit/test_base.cpp)
  if(TARGET test_base)
    target_compile_options(test_base PRIVATE -Wall -Wextra -Werror)
    target_compile_definitions(test_base PRIVATE
      CBOT_TEST_CONFIG_DIR="${CMAKE_CURRENT_SOURCE_DIR}/configs"
    )
    target_link_libraries(test_base cbot_base_runtime)
  endif()

  # Pure cbot_core unit test: links ONLY cbot_core (proves zero rclcpp / base_runtime coupling!)
  ament_add_gtest(test_core_engine tests/unit/test_core_engine.cpp)
  if(TARGET test_core_engine)
    target_compile_options(test_core_engine PRIVATE -Wall -Wextra -Werror)
    target_link_libraries(test_core_engine cbot_core)
  endif()

  ament_add_gtest(test_tick_watchdog tests/smoke/test_tick_watchdog.cpp)
  if(TARGET test_tick_watchdog)
    target_compile_options(test_tick_watchdog PRIVATE -Wall -Wextra -Werror)
    target_compile_definitions(test_tick_watchdog PRIVATE
      CBOT_TEST_CONFIG_DIR="${CMAKE_CURRENT_SOURCE_DIR}/configs"
    )
    target_link_libraries(test_tick_watchdog cbot_core cbot_base_runtime cbot_services)
  endif()
endif()

ament_package()
