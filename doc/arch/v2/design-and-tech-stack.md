# V2 架构详细选型、模块落位与 Workflow 双引擎设计

> **适用标准**：严格 **C++17**（不使用 C++20/23 特性），目标平台为运行 **ROS 2** 的消费级嵌入式 Linux SoC（典型内存 512MB～1GB），首发品类为**无边界割草机器人**。

---

## 一、 `base/` 工具库精选（严格 C++17）

`base/` 在目录上保持统一、直观，在 CMake 编译目标上拆为 **`base_utils`**（纯计算、零网络/线程，`src/core/` 仅允许链接它）与 **`base_runtime`**（带 I/O 与线程，`adapters/` 与 `services/` 链接）。

### 1.1 `base/utils/` 选型清单

| 能力 | 推荐方案（C++17） | 选型理由 | V2 骨架落地方式 |
| :--- | :--- | :--- | :--- |
| **日志** | 极薄宏封装 + 底层 **`spdlog` (`1.9.2`) + `fmt` (`8.1.1`)**（容器系统库） | ROS 2 环境自带 `libspdlog`/`libfmt`，零新增依赖；避开 `RCLCPP_INFO` 的 `printf` 风险、同步写盘卡主循环及不自动切分撑爆 Flash 的问题，同时不让 `core/` 绑定 `rclcpp` 头文件 | `base/utils/include/cbot/base/utils/log.hpp`（异步 + 滚动文件 sink，`fmt` 语法） |
| **枚举反射** | **`magic_enum` (`v0.9.7`)**（单头文件，已拷贝） | `EnumName(state)` 自动转字符串，写状态机日志零样板代码（68KB） | `base/utils/include/cbot/base/utils/enum_utils.hpp` |
| **错误码与返回值** | **`tl::expected` (`v1.1.0`)**（单头文件，已拷贝） | C++17 版 `std::expected`（`Result<T>`），统一错误码分段，杜绝模糊 `-1/-2`（100KB） | `base/utils/include/cbot/base/utils/error_code.hpp` |
| **时钟抽象** | 极薄 **`IClock` + `DeadlineTimer`** | 业务层统一取时间，不混用 `steady_clock` / `time()`；ROS 2 真机/仿真接 `node->now()`，零成本兼容 `use_sim_time` | `base/utils/include/cbot/base/utils/clock.hpp` |
| **顶层状态机** | **自研极简 HFSM（~60 行）** | 顶层大状态仅十余个，结合 `magic_enum` 自动记录状态跃迁日志，避开 `Boost.SML` 等复杂模板库 | `base/utils/include/cbot/base/utils/hfsm.hpp` |
| **Workflow 编排** | **V2 首选：自研极简 YAML 编排器**（并预留 `BehaviorTree.CPP v4` 接入接口） | 详见下方第四章对比与双引擎接口设计 | `base/utils/include/cbot/base/utils/workflow.hpp` |

### 1.2 `base/runtime/` 选型清单

| 能力 | 推荐方案（C++17） | 选型理由 | 明确不引入项 |
| :--- | :--- | :--- | :--- |
| **JSON** | **`nlohmann/json` (`v3.11.3`)**（单头文件，已拷贝） | C++17 生态最流行、语法类 Python 字典，已剔除 `.git`/测试仅留单头文件（904KB） | — |
| **YAML** | **`yaml-cpp` (`0.7.0`)**（容器系统库） | ROS 2 官方源原生自带，支持 `products/*.yaml` 继承（带环检测）与 `workflows/*.yaml` 解析 | — |
| **线程池** | **`BS::thread_pool` (`v4.1.0`)**（单头文件，已拷贝）+ 自封 **`DoneQueue`** | 轻量稳定（60KB）；强制后台任务只收值拷贝/文件路径，结果经 `DoneQueue` 回主线程消费 | 禁止业务层直接暴露裸锁操作主状态 |
| **HTTP / HTTPS** | **`yhirose/cpp-httplib` (`v0.18.3`)**（单头文件，已拷贝）+ 容器 OpenSSL `3.0.2` | 单头文件 344KB，直接复用容器自带 `libssl-dev` 实现真实 HTTP/HTTPS 客户端，零 `libcurl-dev` 依赖 | — |
| **原子落盘** | **`AtomicFile`**（自研 ~70 行 POSIX `fsync` + `rename`） | 防止配置或任务断点写盘中途掉电损坏文件 | — |
| **单元测试** | **`GoogleTest` (`1.11.0` / `ament_cmake_gtest`)** | C++17 与 ROS 2 `colcon test` 标配 | — |
| **明确暂不引入** | — | — | **不引 MQTT 客户端**（由系统基座 IoT 守护进程承载）；**暂不做 Python CI 校验脚本**（后续单独补齐） |

> 全部拷贝库与容器预装库的精确版本、License、体积与升级规范统一登记在 **[base/third_party/README.md](src/middle_platform/base/third_party/README.md)**。

---

## 二、 为什么不直接散落调用 ROS 2 自带 `RCLCPP_INFO`？

ROS 2 默认的 `rcl_logging_spdlog` 底层确实基于 `spdlog`，但业务层直接调用 `RCLCPP_INFO` 会带来 3 个实际问题：

1. **同步 I/O 与 Flash 风险**：ROS 2 默认日志同步写文件并发布 `/rosout`，且**不按文件大小自动循环覆盖**，长时间量产运行容易写满 Flash 或在写盘瞬间抖动 20ms 主循环；
2. **依赖倒挂**：一旦 `src/core/` 或 `src/biz/` 直接包含 `<rclcpp/rclcpp.hpp>`，纯单测就必须拉起 ROS 2 上下文；
3. **开发体验**：`RCLCPP_INFO` 为 `printf` 风格且需到处传递 `Logger` 引用。

因此 V2 统一封装 `CBOT_LOG_*` 宏：**复用系统里已有的 `spdlog` 开启异步滚动文件 sink**；调试期只需在 `app/` 挂一个极薄的桥接 sink 将 `WARN/ERROR` 同步发往 ROS 2 `/rosout`，兼顾量产安全与开发便利。

---

## 三、 蓝牙（BLE）、4G（LTE）与 GPS（GNSS）显式模块归属

为避免通信通道、硬件接入与业务策略混为一谈，V2 将这三大高频能力显式拆解到对应层次：

| 领域 | 防腐适配层 (`adapters/`) | 设备域层 (`modules/sensors/`) | 业务编排层 (`biz/`) | 非实时伴生服务 (`services/`) |
| :--- | :--- | :--- | :--- | :--- |
| **蓝牙（BLE）** | `adapters/ble/`：对接系统 BLE 服务、二进制拆包、近场遥控帧快路径接入 | — | `biz/states/`（`PairNet` 配网状态机） | `services/connectivity/`：BLE ↔ IoT 断连互备与重传路由 |
| **4G（LTE）与网络** | `adapters/net_os/`：对接系统 4G 模组信息/复位、Wi-Fi `wpa` 与默认路由切换 | — | — | `services/connectivity/`：Wi-Fi/4G 优选容灾、SIM 卡绑定、4G 流量节流；`services/map/` 信号热力图 |
| **GPS / GNSS** | 经 `adapters/hwa/`（4G GPS）或 `adapters/algo/`（RTK 定位）接入 | `modules/sensors/gnss/`：屏蔽 4G/RTK 来源差异，过滤弱信号后写入 `RobotState::gnss` | `biz/mower/anti_theft/`：基站锚点标定与离桩越界电子围栏防盗 | `services/cloud_sync/`：按周期/位移异步 HTTP 上报 GPS 位置 |

---

## 四、 Workflow 编排引擎：自研极简引擎 vs `BehaviorTree.CPP` 对比与双引擎接口

### 4.1 核心策略：当前 V2 用自研，架构层原生保留 `BehaviorTree.CPP v4` 切换能力

为了让团队“**当前版本以最简单、最靠谱的方式先跑起来，后续又能零重构引入 `BehaviorTree.CPP v4` 做对比与演进**”，V2 在 `base/utils/workflow.hpp` 定义极简统一抽象接口 `IWorkflowRunner`：

```text
biz/states & core/engine  --->  IWorkflowRunner (load / tick / reset / name)
                                      ▲
                    ┌─────────────────┴─────────────────┐
                    │                                   │
      [V2 默认实现：已落地]                  [后续对比/演进实现：可插拔]
    SimpleYamlWorkflowRunner               BtCppWorkflowRunner
  (自研极简顺序/重试/超时 YAML 引擎)        (封装 BehaviorTree.CPP v4 XML)
```

* **零入侵对比实验**：`biz/actions/` 中的原子动作（只读 `RobotState`、提交意图、返回 `Running / Success / Failure`）完全独立于具体引擎；后续接入 `BehaviorTree.CPP v4` 时，只需写一层极薄的适配器把同一批 Action 注册进去，就能在同一台机器/同一套测试集上做 AB 对比，**`core/`、`modules/`、`biz/states/` 一行不改**。

### 4.2 两者工程维度对比表

| 对比维度 | 自研极简 YAML 编排器（V2 默认） | `BehaviorTree.CPP v4`（后续对比备选） |
| :--- | :--- | :--- |
| **定位与复杂度** | ~200 行 C++17 代码，支持顺序、条件跳过、重试、逻辑超时 | 成熟完整的开源行为树引擎，支持并发、Reactive 抢占、子树复用 |
| **配置格式** | 直接复用你们习惯的 **YAML**（与 `products/*.yaml` 风格统一） | 默认强绑定 **XML** |
| **调试与排查** | 源码全透明，IDE 直接单步跟进，零黑盒 | 强项是配合 **Groot2** 做图形化可视化监控与拖拽编排 |
| **依赖与编译** | 零额外三方库（仅需 `yaml-cpp`），ARM 交叉编译极快 | 需引入 `BehaviorTree.CPP` 及其依赖，二进制体积与编译时间增加 |
| **适用阶段** | **V2 首期落地首选**：简单、可控、上手成本接近于 0 | 当后续多品类/机械臂/复杂打断子树膨胀，或需要非研发人员用 Groot2 可视化编排时引入评估 |

---

## 五、 V2 编译与冒烟闭环验收标准

V2 不包含具体割草业务逻辑，但必须满足以下 **4 条硬性编译与通电验收标准**：

1. **严格 C++17 零警告编译**：全部模块在 `-std=c++17 -Wall -Wextra -Werror` 下编译零警告通过；
2. **依赖红线成立**：`cbot_core` 仅链接 `base_utils`，不依赖 `base_runtime` 与 `rclcpp` 即可独立编出并运行纯单测；
3. **两进程空壳跑通**：`hwa_node`（`mock` 模式）与 `middle_platform_node` 均可正常加载配置、跑通 20ms Tick 与控制权租约循环并优雅退出；
4. **核心护栏单测全绿**：
   * `hwa/tests/test_motion_arbiter`：验证 `NAV_CTRL` 正常放行与 **300ms 失联超时自动降回 `IDLE` 下发零速刹停**；
   * `middle_platform/tests/unit/test_core_engine`：验证指令仲裁、安规急停一票否决护栏、`SimpleYamlWorkflowRunner` 顺序执行与重试；
   * `middle_platform/tests/smoke/test_tick_watchdog`：验证 20ms 主线程耗时看门狗与后台线程池 `DoneQueue` 无锁回传主线程闭环。
