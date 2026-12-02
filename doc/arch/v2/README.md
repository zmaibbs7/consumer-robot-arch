# 端侧中台与 HWA 架构设计（V2 · ROS 2 可编译骨架版）

> **本版定位**：在 V1 骨架定稿基础上，完成 **C++17 工具库选型、`base/` 编译隔离、标准 ROS 2 Humble 多包工作区（每个包独立 `package.xml` + `ament_cmake`）、蓝牙/4G/GPS 显式落位、Workflow 双引擎接口设计**，并在 **`robotics-develop:humble` 容器**内通过 `make build` / `make test` 与双节点 ROS 2 话题通信冒烟实测。  
> **版本演进存放说明**：V2 的全部文档与可编译 ROS 2 工作区统一沉淀在 `doc/arch/v2/` 目录下，便于清晰对比 V1 → V2 → V3 的演进脉络。

---

## 一、 V2 核心文档与构建入口

| 文档 / 文件 | 说明 |
| :--- | :--- |
| **[V2 选型与模块设计说明](design-and-tech-stack.md)** | C++17 `base/` 工具库精选、ROS 2 日志取舍、蓝牙/4G/GPS 归属、`自研 Workflow vs BehaviorTree.CPP` 对比与双引擎接口设计 |
| **[ROS 2 构建快捷 Makefile](Makefile)** | 对齐团队 Dev Container 模板，一键 `make build`（`colcon build --base-paths src` + Ninja + ccache）、`make test`（`colcon test`）与 `make clean` |

---

## 二、 V2 标准 ROS 2 工作区目录树

严格遵循 ROS 2 `colcon` 工作区布局：全部可编译子项目置于 `src/` 下，**每个包各自独立拥有 `package.xml` 与 `CMakeLists.txt`**（可单包拆仓，也可整仓一条 `make build` 编完）：

```text
doc/arch/v2/
├── README.md                           # 本文件：V2 总览、目录树与容器编译运行指南
├── design-and-tech-stack.md            # V2 技术选型、模块交互与 Workflow 双引擎对比说明
├── Makefile                            # ROS 2 colcon + Ninja + ccache 快捷构建入口（与 Dev Container 模板一致）
└── src/
    ├── cbot_msgs/                      # [ROS 2 接口包] 跨进程共享消息定义（零业务代码）
    │   ├── CMakeLists.txt
    │   ├── package.xml
    │   └── msg/
    │       ├── McuRawFrame.msg         # HWA <-> 中台 易变 MCU 透传帧
    │       ├── ControlLease.msg        # 中台 -> HWA 控制模式 + 300ms 租约续期
    │       └── RobotStatus.msg         # 中台对外状态摘要
    │
    ├── hwa/                            # [ROS 2 C++17 包] HWA 通用硬件接入进程
    │   ├── CMakeLists.txt              # ament_cmake + rclcpp + geometry_msgs + cbot_msgs + ament_cmake_gtest
    │   ├── package.xml
    │   ├── include/hwa/
    │   ├── src/
    │   │   ├── transport/{uart_usb,ros2_mock}/
    │   │   ├── core/{mcu_passthrough,time_sync,imu_odom,motion_arbiter,link_guard}/
    │   │   ├── ipc/
    │   │   └── app/main.cpp            # hwa_node（ROS 2 节点，支持 mode:=mock / real）
    │   └── tests/test_motion_arbiter.cpp # GTest：验证 IDLE 拦截与 300ms 租约超时自动停机
    │
    └── middle_platform/                # [ROS 2 C++17 包] 端侧业务中台进程
        ├── CMakeLists.txt              # ament_cmake + rclcpp + spdlog + yaml-cpp + ament_cmake_gtest
        ├── package.xml
        ├── configs/
        │   ├── products/{mower_base.yaml,mower_demo.yaml}
        │   └── workflows/demo_work.yaml
        ├── base/
        │   ├── third_party/            # 轻量单头文件三方库接入说明
        │   ├── utils/                  # [target: cbot_base_utils] spdlog 异步滚动日志宏、error_code、IClock、HFSM、IWorkflowRunner
        │   └── runtime/                # [target: cbot_base_runtime] 线程池+DoneQueue、yaml-cpp 配置加载、JSON、HTTP(cpr)
        ├── src/
        │   ├── core/{state,engine}/    # [target: cbot_core，仅链接 cbot_base_utils，零 rclcpp 依赖]
        │   ├── modules/
        │   │   ├── mcu_domain/         # 电池 / 底盘 / 刀盘 / 安规域骨架
        │   │   └── sensors/{gnss,rtk,lidar,camera,rain}/
        │   ├── adapters/{hwa,algo,ble,iot,net_os,ota_base,sim}/
        │   ├── biz/{states,actions,common,mower}/
        │   ├── services/{connectivity,map,hmi,cloud_sync}/
        │   └── app/main.cpp            # middle_platform_node（MultiThreadedExecutor + 2 CallbackGroup + 20ms Tick）
        └── tests/
            ├── unit/test_core_engine.cpp   # GTest：cbot_core 纯单测（零 rclcpp 依赖）
            └── smoke/test_tick_watchdog.cpp# GTest：20ms 耗时看门狗 + DoneQueue + yaml-cpp 继承校验
```

---

## 三、 容器内 ROS 2 编译、测试与运行指南

### 方式 1：在 Dev Container 内直接编译（日常开发主力）
使用团队模板脚本打开开发容器（`open_devcontainer.sh`），在容器内进入挂载路径 `/projects/temp/consumer-robot-arch/doc/arch/v2`：
```bash
make build   # 默认 Debug 模式（colcon + Ninja + ccache，自动生成 build/compile_commands.json）
make test    # 运行全工作区 colcon test (GTest) 并输出汇总
```

### 方式 2：宿主机一键通过 `docker run -v` 挂载进容器编译与测试
```bash
docker run --rm \
  -v "$(pwd)/doc/arch/v2:/workspace" \
  -w /workspace \
  robotics-develop:humble \
  bash -c "make build && make test"
```

### 验证 ROS 2 节点运行与跨进程通信（容器内）
```bash
# 终端 1：启动 HWA（mock 模式，周期发送 85% 电量透传帧）
source /opt/ros/humble/setup.bash && source install/setup.bash
ros2 run hwa hwa_node

# 终端 2：启动中台节点（加载 mower_demo.yaml，接收 HWA 透传帧并续约控制权）
source /opt/ros/humble/setup.bash && source install/setup.bash
ros2 run middle_platform middle_platform_node

# 终端 3：观察话题闭环
ros2 topic echo /cbot/robot_status
ros2 topic echo /cbot/control_lease
```
