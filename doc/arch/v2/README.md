# 端侧中台与 HWA 架构设计（V2 · 可编译骨架版）

> **本版定位**：在 V1 骨架定稿基础上，完成 **C++17 工具库选型、`base/` 依赖隔离、ROS 2 跨进程接口包、蓝牙/4G/GPS 模块显式落位、Workflow 双引擎扩展设计**，并落地一套**零业务逻辑、但完整可编译可冒烟运行**的 C++17 工程骨架。  
> **版本演进存放说明**：V2 的全部文档与可编译骨架源码统一沉淀在 `doc/arch/v2/` 目录下，便于清晰对比 V1 → V2 → V3 的演进脉络。

---

## 一、 V2 核心文档导航

| 文档 / 文件 | 说明 |
| :--- | :--- |
| **[V2 选型与模块设计说明](design-and-tech-stack.md)** | C++17 `base/` 工具库精选、ROS 2 日志取舍、蓝牙/4G/GPS 归属、`自研 Workflow vs BehaviorTree.CPP` 对比与双引擎接口设计 |
| **[顶层 CMakeLists.txt](CMakeLists.txt)** | 支持标准 CMake 与 ROS 2 `colcon build` 的统一编译入口（含 `ENABLE_ROS2` 开关） |
| **[零依赖 Makefile](Makefile)** | 在无 ROS 2 / 无 CMake 的开发机（如 macOS / 纯 Linux）上一键以 C++17 编译并跑通全部单测与空壳程序 |

---

## 二、 V2 完整目录树

```text
doc/arch/v2/
├── README.md                           # 本文件：V2 总览、目录树与编译运行指南
├── design-and-tech-stack.md            # V2 技术选型、模块交互与 Workflow 双引擎对比说明
├── CMakeLists.txt                      # 顶层 CMake 构建入口
├── Makefile                            # 零外部依赖一键 C++17 编译与测试验证脚本
├── cmake/
│   └── compiler_options.cmake          # 统一 C++17、严格告警 (-Wall -Wextra -Werror)、ASan/TSan 开关
├── cbot_msgs/                          # 跨进程共享 ROS 2 接口包（仅 .msg 定义，零业务代码）
│   ├── CMakeLists.txt
│   ├── package.xml
│   └── msg/
│       ├── McuRawFrame.msg             # HWA <-> 中台 易变 MCU 透传帧
│       ├── ControlLease.msg            # 中台 -> HWA 控制模式 + 300ms 租约续期
│       └── RobotStatus.msg             # 中台对外状态摘要
├── hwa/                                # HWA 通用硬件接入进程（独立 ROS 2 C++17 包）
│   ├── CMakeLists.txt
│   ├── package.xml
│   ├── include/hwa/                    # 核心数据结构、ITransport、MotionArbiter、IPC 接口
│   ├── src/
│   │   ├── transport/{uart_usb,ros2_mock}/
│   │   ├── core/{mcu_passthrough,time_sync,imu_odom,motion_arbiter,link_guard}/
│   │   ├── ipc/
│   │   └── app/main.cpp                # hwa_node 启动入口（支持 real / mock）
│   └── tests/test_motion_arbiter.cpp   # 300ms 租约超时自动停机单测
└── middle_platform/                    # 端侧业务中台进程（独立 ROS 2 C++17 包）
    ├── CMakeLists.txt                  # 严格声明 base_utils / base_runtime / cbot_core 依赖红线
    ├── package.xml
    ├── configs/
    │   ├── products/{mower_base.yaml,mower_demo.yaml}
    │   └── workflows/demo_work.yaml
    ├── base/
    │   ├── third_party/                # 轻量单头文件三方库接入说明
    │   ├── utils/                      # [base_utils] 异步滚动日志宏、error_code、IClock、HFSM、IWorkflowRunner
    │   └── runtime/                    # [base_runtime] 线程池+DoneQueue、YAML 配置加载、JSON、HTTP(cpr)
    ├── src/
    │   ├── core/{state,engine}/        # [cbot_core，仅链接 base_utils] RobotState、主调度、仲裁、安全护栏
    │   ├── modules/
    │   │   ├── mcu_domain/             # 电池 / 底盘 / 刀盘 / 安规域骨架
    │   │   └── sensors/{gnss,rtk,lidar,camera,rain}/
    │   ├── adapters/{hwa,algo,ble,iot,net_os,ota_base,sim}/
    │   ├── biz/{states,actions,common,mower}/
    │   ├── services/{connectivity,map,hmi,cloud_sync}/
    │   └── app/main.cpp                # middle_platform_node 入口
    └── tests/
        ├── unit/test_core_engine.cpp   # cbot_core 纯单测（仲裁 + 安全护栏 + 自研 Workflow）
        └── smoke/test_tick_watchdog.cpp# 20ms 主线程耗时看门狗 + 后台 DoneQueue 冒烟测试
```

---

## 三、 编译与运行指南

### 方式 1：ROS 2 环境（`colcon build`，板端 / Docker 正式编译）
```bash
cd doc/arch/v2
colcon build --cmake-args -DENABLE_ROS2=ON
```

### 方式 2：普通 Linux / macOS 纯 CMake（无需 ROS 2，秒编跑单测）
```bash
cd doc/arch/v2
cmake -S . -B build -DENABLE_ROS2=OFF
cmake --build build -j
ctest --test-dir build --output-on-failure
```

### 方式 3：零依赖极速验证（仅需 C++17 编译器与 `make`）
```bash
cd doc/arch/v2
make test       # 编译全部空壳与测试，并运行全部单测 + 空壳冒烟
make clean      # 清理构建产物
```
