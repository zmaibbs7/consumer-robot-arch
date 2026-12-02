# 端侧业务中台架构设计（V1 · 最终骨架版）

> **本版定位**：面向**通用消费级家用机器人**（首发落地**割草机**，兼顾扫地、泳池等品类扩展）的端侧业务中台 V1 骨架设计，基于 **ROS 2 + 现代 C++**（典型内存 512MB～1GB）。  
> **核心理念**：**易用性与简单优雅第一**——源码造标准积木、配置做声明式组合、依托 ROS 2 原生机制做极简线程模型、用低成本 **CI/CD 自动化门禁**替代复杂的运行时防御，做到“写代码顺手、看架构清晰、扩机型省心”。（本版聚焦骨架、依赖、线程、模块与关键取舍，零代码、零公式。）

---

## 一、 源码目录树

顶层收敛为 **3 个一级目录**（统一工具底座 `base/`、产品与流程配置 `configs/`、核心源码 `src/`）；`src/` 内部按 **6 个职责正交的层次**单向组织：

```text
middle-platform/
├── base/                       # 基础设施底座（统一命名易理解，CMake 内部拆两个编译目标）
│   ├── utils/                  #   纯基础工具（零网络/线程：log 封装、FSM/BT 基础工具、ROS 时钟封装）← core 仅链接它
│   └── runtime/                #   带 I/O 与三方库工具（线程池、HTTP/MQTT 客户端、JSON、文件读写及 third_party）
├── configs/                    # 产品与流程配置（消灭老中台 C++ 产品目录复制粘贴）
│   ├── products/               #   产品能力装配单 YAML（支持继承覆写：硬件选配 + 参数阈值 + 安规策略）
│   └── workflows/              #   高层自治任务编排 YAML（组合 biz/actions 原子动作，由 Python CI 静态校验）
└── src/                        # 中台核心源码（严禁循环依赖）
    ├── core/                   # 1. 纯净核心层（仅依赖 base/utils，零硬件、零网络、零具体品类）
    │   ├── state/              #    唯一权威状态表（RobotState，按域划分单写者切片 + 只读镜像快照）
    │   └── engine/             #    20ms 主循环调度、指令仲裁、意图收集、统一出口安全护栏
    │
    ├── modules/                # 2. 设备域逻辑层（只吃标准结构体，不碰 MCU 裸字节）
    │   ├── mcu_domain/         #    电池温控、底盘/刀盘/执行器保护、安规传感去抖（真机与仿真 100% 同路径）
    │   └── sensors/            #    外挂感知硬件管控（雷达、相机、RTK、雨淋传感器等）
    │
    ├── adapters/               # 3. 防腐边界层（所有外部 ROS 2 通信与二进制协议解包止步于此）
    │   ├── hwa/                #    对接 HWA 进程 + 易变 MCU 透传帧二进制 Codec（把裸字节挡在门外）
    │   ├── algo/               #    对接算法进程（SLAM / 导航 / AI 调度与状态摘要）
    │   ├── gateway/            #    对接 BLE / IoT 通道、Wi-Fi/4G 网络优选与双通道互备
    │   ├── sys_base/           #    对接系统基座（OTA 刷写基座与系统底层服务）
    │   └── sim/                #    Docker 仿真注入（直接产出与 adapters/hwa 同构的标准结构体）
    │
    ├── biz/                    # 4. 业务编排层（运行在主线程，状态驱动）
    │   ├── states/             #    顶层互斥大状态（含建图 / 配网 / 产测 / 遥控等强交互二级状态机）
    │   ├── actions/            #    标准原子动作库（供 workflows 编排调用，只提交意图，不直接发 ROS）
    │   ├── common/             #    跨品类通用业务规则（离线预约、勿扰、回充策略、OTA 准入）
    │   └── mower/              #    首发品类专属扩展（RTK 扫描、GNSS 防盗围栏、防伤草等；后续并行扩展 vacuum/pool）
    │
    ├── services/               # 5. 非实时伴生服务层（明确线程归属，只读状态镜像，禁止反写 RobotState）
    │   ├── map/                #    多地图管理、编辑、备份与不可变版本快照（供高频只读 GET 无锁读取）
    │   ├── hmi/                #    订阅只读状态镜像驱动机身屏幕页面栈、多语言语音队列、灯效优先级
    │   └── cloud_sync/         #    纯后台线程池任务（日志/地图/照片队列上传、语音包下载、数据埋点）
    │
    └── app/                    # 6. 启动与装配入口（加载校验 configs/，组装各层，拉起 ROS 2 执行器与后台线程池）
```

---

## 二、 大致架构设计

### 2.1 分层依赖图（靠 CMake 物理守住单向依赖）

```mermaid
flowchart BT
    BU["base/utils\n（纯基础工具：log / FSM·BT / ROS 时钟封装）"]
    BR["base/runtime\n（重 I/O 与三方库：线程池 / HTTP·MQTT / JSON）"]

    subgraph CORE["src/core/（零硬件、零网络、零具体品类）"]
        ST["state/\n唯一状态表 RobotState + 只读镜像"]
        ENG["engine/\n20ms 调度 / 仲裁 / 意图收集 / 安全护栏"]
        ENG --> ST
    end

    MOD["src/modules/\n纯设备域逻辑（不碰裸字节）"]
    ADP["src/adapters/\n防腐边界层（ROS 2 / MCU Codec / 通道融合 / 仿真）"]
    BIZ["src/biz/\n大状态 / 原子动作 / 通用规则 / 品类专属扩展"]
    SVC["src/services/\n非实时伴生服务（地图快照 / HMI 视图 / 云端同步）"]
    APP["src/app/\n配置加载校验与全局装配启动"]

    BR --> BU
    CORE --> BU
    MOD --> CORE & BU
    BIZ --> CORE & MOD & BU
    ADP --> CORE & BR
    SVC --> CORE & BR
    APP --> CORE & MOD & BIZ & ADP & SVC & BR
```

### 2.2 运行期整机数据流图

```mermaid
flowchart TB
    UP["上行交互端：手机 App / IoT 云端 / 近场 BLE / 机身按键与屏幕"]

    subgraph MID["端侧业务中台进程 (middle-platform · ROS 2)"]
        direction TB

        subgraph IN["边界适配与通道入口 (adapters/)"]
            CTRL_IN["控制面回调（主回调组）\nHWA 透传帧 Codec / 蓝牙遥控 / 算法摘要"]
            HEAVY_IN["重解析与只读查询（独立回调组）\nApp 大 JSON 解析 / 高频 GET（拉地图分片与轨迹）"]
        end

        MOD["设备域逻辑 (modules/)\n电池温控 / 堵转保护 / 安规去抖"]

        subgraph MAIN["唯一核心主循环 (main_ros_thread · 20ms Tick)"]
            DONE_Q["排空后台 DoneQueue"]
            STATE["唯一权威状态表 (RobotState)"]
            DECIDE["仲裁 -> 大状态机 / Workflow -> 意图收集 -> 统一安全护栏"]
            DONE_Q --> STATE <--> DECIDE
        end

        MIRROR["只读状态镜像 + 不可变地图快照"]
        HMI["HMI 视图服务 (services/hmi)\n按状态优先级自动驱动屏幕 / 灯效 / 语音"]
        BG["后台线程池 (bg_pool · services/cloud_sync & 落盘)\n文件上传下载 / 地图备份 / 配置写盘"]

        CTRL_IN --> MOD --> MAIN
        HEAVY_IN -->|"解析后精简事件"| MAIN
        MAIN -->|"帧尾刷新镜像"| MIRROR
        HEAVY_IN -->|"无锁直读响应 GET"| MIRROR
        MIRROR --> HMI
        MAIN -->|"投递值拷贝/文件路径"| BG
        BG -.->|"结果入 DoneQueue"| DONE_Q
    end

    HWA["独立进程：HWA 通用硬件接入层\n（MCU 易变帧透传 / 时间同步 / 控制权租约 / IMU 与里程计直出）"]
    ALGO["独立进程群：算法块\n（SLAM / 导航 / AI / RTK）"]
    BASE["底层系统基座服务\n（BLE / IoT / 网络管理 / OTA 刷写）"]

    UP <--> IN
    MAIN -->|"帧尾统一发出 ROS 2 控制指令"| HWA & ALGO & BASE
    HMI -->|"UI/灯效帧"| HWA
    HWA -->|"透传帧 + 同步时间"| CTRL_IN
    ALGO -->|"任务进度 / 定位状态"| CTRL_IN
    HWA <==>|"高频 IMU/里程计直出 + 受租约管控的 cmd_vel 直连"| ALGO
```

---

## 三、 线程设计（贴合 ROS 2 原生机制的极简 3 类线程）

放弃复杂的自研 5 线程与手写无锁队列，充分利用 ROS 2 原生执行器与 `CallbackGroup`，兼顾**开发极简、零业务锁、防大载荷卡顿**：

| 线程名称 | 数量 | 实现机制 | 负责什么活 | 核心纪律（防踩坑） |
| :--- | :---: | :--- | :--- | :--- |
| **`main_ros_thread`（核心主循环线程）** | **唯一 1 个** | ROS 2 主 `MutuallyExclusiveCallbackGroup` + **20ms 定时 Tick** | 排空 `DoneQueue`；处理 HWA 透传帧、算法状态、遥控等控制面回调；运行状态机、Workflow、预约判断、安全护栏；帧尾统一发指令并刷新只读镜像 | **全核心业务零互斥锁**；严禁解析大 JSON、严禁同步磁盘/网络 I/O（由 **CI/CD 耗时检测**兜底拦截） |
| **`query_parse_thread`（慢解析与查询线程）** | 1 | ROS 2 独立 `CallbackGroup` | 承接 App 大体积 JSON 拆包（转成精简结构体投递给主线程）；无锁读取状态镜像与不可变地图快照，直接响应高频 `GET`（地图分片、轨迹查询） | **只读不改业务状态**；把大载荷与高频查询挡在主线程之外，保护 20ms 节拍与遥控不抖动 |
| **`bg_pool`（后台重活线程池）** | 1～2 | `base/runtime` 线程池（`app/` 实例化并注入） | `cloud_sync`（日志/照片/地图上传、语音包下载）、配置与断点写盘、地图备份与压缩打包 | 只接收**值拷贝或只读文件路径**；**严禁触碰主线程业务对象**，执行完毕仅将结果结构塞回 `DoneQueue` 由主线程下一 Tick 消费 |

---

## 四、 功能模块清单

按模块性质收敛为 5 组，确保每个功能都有**唯一且无重叠的归属**：

| 分组 | 模块名称 | 目录归属 | 核心职责说明 |
| :--- | :--- | :--- | :--- |
| **核心引擎** | **权威状态与主调度引擎** | `src/core/state/` + `src/core/engine/` | 维护唯一状态表 `RobotState` 与只读镜像；负责 20ms Tick 驱动、多源指令优先级仲裁、意图收集与统一出口安全护栏 |
| **设备域逻辑** | **MCU 设备域与外挂传感** | `src/modules/mcu_domain/` + `src/modules/sensors/` | 基于标准化结构体完成电池温控与充放电保护、底盘/刀盘/执行器堵转保护、安规传感去抖，以及雷达/相机/RTK/雨淋管控（真机与 Docker 仿真完全同路径） |
| **业务编排层**（主线程） | **顶层大状态与交互向导** | `src/biz/states/` | 管理待机/作业/建图/回充/遥控/配网/升级/急停/故障/产测互斥大状态，直接以清晰 C++ 二级状态机承接强交互向导 |
| | **原子动作与高层流程配置** | `src/biz/actions/` + `configs/workflows/` | 沉淀标准化原子动作（出桩、重定位、作业、脱困、回充、维护等），通过 YAML 组合各机型高层自治流程 |
| | **跨品类通用规则与首发品类扩展** | `src/biz/common/` + `src/biz/mower/` | `common/` 承接离线定时预约、勿扰、回充与 OTA 准入；`mower/` 隔离割草专属业务（RTK 扫描、GNSS 防盗围栏、防伤草），避免污染通用层 |
| **非实时伴生层** | **地图与快照服务** | `src/services/map/` | 多地图管理、编辑、备份找回、信号热力图；产出不可变版本快照供 `query_parse_thread` 无锁响应高频 `GET` |
| | **本地人机视图服务（HMI）** | `src/services/hmi/` | 单向订阅状态镜像与一次性提示事件，按优先级驱动机身屏幕页面栈、多语言语音队列与机身灯效，彻底消除多任务抢灯/抢屏 |
| | **云端同步与运维服务** | `src/services/cloud_sync/` | 跑在 `bg_pool` 的日志/崩溃包/照片/地图队列上传（退避重试）、语音包下载与数据埋点 |
| **防腐边界层** | **外部进程、Codec 与仿真适配** | `src/adapters/` | 对接 **HWA**（含易变 MCU 帧二进制 Codec）、**算法进程**、**BLE/IoT 与 Wi-Fi/4G 双通道互备网关（`gateway/`）**、**OTA 基座**及 **Docker 仿真直通适配** |

---

## 五、 关键设计决策、取舍理由与 CI/CD 护栏

本章记录本版 V1 评审收敛过程中的核心取舍，确保团队理解**“为什么这样设计、哪些复杂度被刻意绕过、哪些隐患交给 CI/CD 兜底”**：

| 决策议题 | 最终方案 | 为什么这么选（综合代价、易用性与中台原则） | 配套工程 / CI 护栏 |
| :--- | :--- | :--- | :--- |
| **1. `base/` 统一底座与编译隔离** | 顶层合为统一的 `base/`，CMake 内部拆为 `base/utils` 与 `base/runtime` 两个目标 | 概念上“一切业务基于 `base/`”最直观易懂；但物理拆开后 `core/` 不会拖入 `curl/HTTP/线程池`，既保住核心层毫秒级编译与纯单测，又防止队友手滑在状态机里调网络 I/O | CMake 依赖红线：`src/core/` 仅允许链接 `base/utils`，CI 静态检查违规 `#include` |
| **2. 取消 `IBattery/IScreen` 虚接口泛滥，采用“读-视-写”三分** | 读数据直读 `RobotState`；HMI 改为订阅状态视图；执行器/导航保留精简意图接口供 Action 调用 | Workflow 若直接调用 `led->setGreen()`，极易覆盖高优故障红灯导致优先级打架；读传感器走虚接口则徒增样板代码。保留精简执行意图接口兼顾了写 Action 的顺手度，且保证所有输出在帧尾统一过安全护栏 | 安全护栏出口集中拦截；HMI 严禁反向写入 `RobotState` |
| **3. ROS 2 单主线程 + 独立查询回调组 + 后台线程池** | 放弃手写 5 线程无锁队列，回归 ROS 2 主线程 20ms Tick + 1 个查询回调组 + 后台线程池（`DoneQueue` 回传） | 512MB～1GB 内存 + ROS 2 环境下，单主线程开发调试最顺手、零业务锁；仅把真正会卡顿主循环的“大 JSON / 高频 `GET`”和“上传写盘”剥离，用极低代码代价规避主线程卡死和后台线程数据竞争 | **CI/CD 自动化耗时门禁**：压测并监控 `main_ros_thread` 单次回调与 20ms Tick 耗时，超阈值直接拦合入，彻底规避阻塞回调混入主线程 |
| **4. `configs/workflows/` YAML 编排边界** | 高层自治流程用 YAML 编排；强交互向导（建图/配网/产测）与复杂计算保留在 C++ | 彻底消灭老中台 `biz2` 复制粘贴十几份 C++ 产品流水线的维护噩梦；同时明确禁止在 YAML 中写复杂 `if/while` 逻辑，防止演变成难调试的脚本语言 | **Python CI 静态校验脚本**：合入前自动校验 YAML 格式、Action 名称存在性、参数 Schema 及与 `products/*.yaml` 硬件能力开关的一致性 |
| **5. 裸帧 Codec 留在 `adapters/hwa/`** | HWA 透传机型易变帧，但中台在 `adapters/hwa/` 完成二进制解包，不穿透进 `modules/` | 既避免改一个按键/屏幕位域就要 HWA + 中台双仓联调，又保证 `adapters/sim/` 与真机向 `modules/mcu_domain/` 输出完全同构的标准结构体，Docker 仿真能 100% 测到电池温控、堵转保护和安规去抖 | 禁止 `modules/` 与 `biz/` 出现任何串口协议位域与字节偏移代码 |
| **6. 复杂仿真加速与回放留待后续，V1 只守住 1 条零成本习惯** | V1 不引入重型回放/超倍速仿真框架，仅要求业务超时统一使用 ROS 2 `node->now()` | 全栈仿真加速受限于导航与物理引擎，V1 过早设计收益低、代价高；但统一使用 ROS 2 原生 `node->now()` 几乎零成本，后续开启 `use_sim_time:=true` 即可无痛对接 Docker 仿真时钟 | CI 静态扫描：业务层禁止混用 `std::chrono::steady_clock` / `time()` 与 `node->now()` |
