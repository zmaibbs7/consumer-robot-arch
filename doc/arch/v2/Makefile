# Zero-dependency C++17 build & test verification script for V2 skeleton.
# Use `colcon build` in ROS 2 or `cmake` when available; use `make test` anywhere with clang++/g++.

CXX      ?= c++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -Werror -O2 -pthread
BUILD    := build_make

MP_INC_UTILS   := -Imiddle_platform/base/utils/include -Imiddle_platform/base/third_party
MP_INC_RUNTIME := $(MP_INC_UTILS) -Imiddle_platform/base/runtime/include
MP_INC_CORE    := $(MP_INC_UTILS) -Imiddle_platform/src/core/include
MP_INC_ALL     := $(MP_INC_RUNTIME) -Imiddle_platform/src/core/include -Imiddle_platform/src

HWA_INC := -Ihwa/include

MP_BASE_UTILS_SRCS := middle_platform/base/utils/src/workflow.cpp
MP_BASE_RT_SRCS    := middle_platform/base/runtime/src/thread_pool.cpp \
                      middle_platform/base/runtime/src/config_loader.cpp
MP_CORE_SRCS       := middle_platform/src/core/src/state/robot_state.cpp \
                      middle_platform/src/core/src/engine/brain_engine.cpp
MP_MOD_SRCS        := middle_platform/src/modules/mcu_domain/mcu_domain.cpp \
                      middle_platform/src/modules/sensors/gnss/gnss_module.cpp \
                      middle_platform/src/modules/sensors/rtk/rtk_module.cpp \
                      middle_platform/src/modules/sensors/lidar/lidar_module.cpp \
                      middle_platform/src/modules/sensors/camera/camera_module.cpp \
                      middle_platform/src/modules/sensors/rain/rain_module.cpp
MP_ADP_SRCS        := middle_platform/src/adapters/hwa/hwa_adapter.cpp \
                      middle_platform/src/adapters/algo/algo_adapter.cpp \
                      middle_platform/src/adapters/ble/ble_adapter.cpp \
                      middle_platform/src/adapters/iot/iot_adapter.cpp \
                      middle_platform/src/adapters/net_os/net_os_adapter.cpp \
                      middle_platform/src/adapters/ota_base/ota_base_adapter.cpp \
                      middle_platform/src/adapters/sim/sim_adapter.cpp
MP_BIZ_SRCS        := middle_platform/src/biz/states/top_states.cpp \
                      middle_platform/src/biz/actions/action_registry.cpp \
                      middle_platform/src/biz/common/common_rules.cpp \
                      middle_platform/src/biz/mower/anti_theft.cpp
MP_SVC_SRCS        := middle_platform/src/services/connectivity/connectivity_service.cpp \
                      middle_platform/src/services/map/map_service.cpp \
                      middle_platform/src/services/hmi/hmi_service.cpp \
                      middle_platform/src/services/cloud_sync/cloud_sync_service.cpp

HWA_CORE_SRCS      := hwa/src/transport/uart_usb/uart_usb_transport.cpp \
                      hwa/src/transport/ros2_mock/ros2_mock_transport.cpp \
                      hwa/src/core/mcu_passthrough/mcu_passthrough.cpp \
                      hwa/src/core/time_sync/time_sync.cpp \
                      hwa/src/core/imu_odom/imu_odom.cpp \
                      hwa/src/core/motion_arbiter/motion_arbiter.cpp \
                      hwa/src/core/link_guard/link_guard.cpp \
                      hwa/src/ipc/hwa_ipc.cpp

.PHONY: all test clean

all: $(BUILD)/hwa_node $(BUILD)/middle_platform_node \
     $(BUILD)/test_motion_arbiter $(BUILD)/test_core_engine $(BUILD)/test_tick_watchdog

$(BUILD):
	mkdir -p $(BUILD)

# Compile cbot_core STRICTLY with MP_INC_CORE (proves zero base_runtime / rclcpp coupling!)
$(BUILD)/test_core_engine: $(MP_BASE_UTILS_SRCS) $(MP_CORE_SRCS) middle_platform/tests/unit/test_core_engine.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) $(MP_INC_CORE) $^ -o $@

$(BUILD)/test_tick_watchdog: $(MP_BASE_UTILS_SRCS) $(MP_BASE_RT_SRCS) $(MP_CORE_SRCS) $(MP_SVC_SRCS) middle_platform/tests/smoke/test_tick_watchdog.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) $(MP_INC_ALL) $^ -o $@

$(BUILD)/middle_platform_node: $(MP_BASE_UTILS_SRCS) $(MP_BASE_RT_SRCS) $(MP_CORE_SRCS) $(MP_MOD_SRCS) $(MP_ADP_SRCS) $(MP_BIZ_SRCS) $(MP_SVC_SRCS) middle_platform/src/app/main.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) $(MP_INC_ALL) $^ -o $@

$(BUILD)/test_motion_arbiter: $(HWA_CORE_SRCS) hwa/tests/test_motion_arbiter.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) $(HWA_INC) $^ -o $@

$(BUILD)/hwa_node: $(HWA_CORE_SRCS) hwa/src/app/main.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) $(HWA_INC) $^ -o $@

test: all
	./$(BUILD)/test_motion_arbiter
	./$(BUILD)/test_core_engine
	./$(BUILD)/test_tick_watchdog
	./$(BUILD)/hwa_node --mode mock
	./$(BUILD)/middle_platform_node --config-dir middle_platform/configs

clean:
	rm -rf $(BUILD) build
