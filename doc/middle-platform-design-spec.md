# 消费级机器人端侧整机中台：架构设计蓝图与工程实现规范

> [!IMPORTANT]
> **文档定位**：本文档是 `consumer-robot-arch` 项目的**核心架构宪章与工程实现蓝图（Design & Implementation Specification）**。若说《端侧整机中台架构深度调研报告》回答的是**“业界有哪些流派、为什么要这样选型（Why）”**，本文档则纯粹聚焦于**“我们的端侧中台理想模型是什么、具体工程架构与代码契约怎么落地（What & How）”**，直接指导后续源码目录组织、接口定义、并发实现、仿真装配与 CI 门禁验收。

---

## 零、 架构边界契约与跨品类同源定位

### 0.1 整机软件栈中的严密隔离边界

本项目聚焦且仅聚焦于 **L4 端侧整机中台层（On-board Middle-Platform）**。中台作为独立守护进程（`cbot_mid_daemon`）运行，与周围三层保持严格的物理与逻辑防火墙：

| 外部交互层级 | 核心职责（非中台范畴） | 与端侧中台层的边界契约 |
| :--- | :--- | :--- |
| **电控固件层（MCU）** | 轮毂/风机/刀盘/推进泵实时 PID、底层传感器高频采样、BMS、硬件级急停保护 | 通过 `IChassisPort` 桥接进程收发离散事件与抽象执行指令；中台不碰任何寄存器与控制环路 |
| **系统软件层（System/BSP）** | Linux 裁剪与启动、设备树、Wi-Fi/4G/BLE 管理、ESP 协处理器驱动、MQTT/IoT 管道、OTA 刷写 | 负责传输链路与 OS 底层服务；**中台核心零 Socket、零网络协议栈、零硬件 SDK 依赖** |
| **核心算法层（Algo）** | SLAM / RTK-VIO / 水下航位推算、AI 视觉/声呐感知、全局覆盖与局部避障规划（PnC） | **独立进程部署**；高频点云/图像/栅格地图走旁路共享内存（SHM）直传，中台仅编排其生命周期与任务目标 |
| **端侧整机中台层（本项目核心）** | **多源事件归一化、全局唯一权威状态（SSOT）、混合决策编排、统一仲裁与安全护栏、确定性录制回放与三级 SIL 仿真** | 纯逻辑确定性调度中枢，向上屏蔽多端交互入口差异，向下屏蔽芯片、外设与算法实现差异 |

### 0.2 跨品类同源复用机制

同一套中台核心库（`libcbot_core`）无差别支撑**扫地机器人、无边界割草机器人、智能泳池机器人**三大品类及全档位衍生 SKU，底层并发、状态、黑板、回放与仿真机制 **100% 同源复用**，仅通过配置资产分化品类特征：

* **扫地机器人配置包**：侧重高频用户实时交互打断（划区/指哪扫哪/吸力水量动态调整）、全能基站（集尘/热水洗布/补水排污/热风烘干）与外扩执行器（仿生机械臂、延边机械臂、底盘抬升）多步握手子树。
* **割草机器人配置包**：侧重多草坪跨通道长程拓扑调度、定位等级平滑退化仲裁（RTK Fix → Float → VIO 短时盲走 → 原地驻留）及高等级人身安全硬件抢占（离地/倾翻/雨水/刀盘过流毫秒级停刀，满足 IEC 60335-2-107）。
* **泳池机器人配置包**：侧重水下零人工干预的全闭环离线自治、三维多阶段自适应流转（入水自检 → 排气下潜 → 池底清扫 → 爬壁越障 → 水线刷洗 → 低电寻岸上浮停靠）与出水后离线快照批量结算。

---

## 一、 理想架构模型：从第一性原则出发的理论内核

在展开工程细节之前，我们先确立剥离一切具体语言、操作系统与通信工具后的**理想架构原型**。所有的工程实现，都是这一理想模型在嵌入式资源约束下的忠实投影。

### 1.1 第一性原则本质定义

物理世界是连续、异步并发、充满随机抖动且不可逆的；而消费级机器人的整机行为必须是离散、有序、绝对安全且因果可完备重演的。因此，端侧中台的本质是一个运行在离散逻辑时间轴上的 **“受安全不变量约束的确定性状态转换自动机（Safety-Constrained Deterministic State Transducer）”**：

$$\text{State}_{k},\; \text{RawIntents}_{k} = \mathcal{F}_{\text{pure}}\big(\text{State}_{k-1},\; \text{Fact}_{k},\; \text{Profile}\big)$$

$$\text{SafeState}_{k},\; \text{SafeIntents}_{k} = \mathcal{G}_{\text{shield}}\big(\text{State}_{k},\; \text{RawIntents}_{k}\big)$$

### 1.2 支撑理想模型的五大架构公理

1. **公理一（逻辑时间与全序因果）**：“时间流逝”只是名为 `TimeElapsed(Δτ)` 的普通输入事实。一切并发外部刺激进入内核前，必须坍缩为全局严格单调全序的不可变原子事实流（`AtomicFact`）。相同初始状态 + 相同事实流 = 100% 恒等演化轨迹。
2. **公理二（纯演算内核与命令式外壳分离）**：整机仅存唯一权威世界状态（`WorldState`）。单步演化必须先在无锁、无 I/O 的纯函数内核中完整算出新状态与声明式意图集（`EffectIntent`），待新状态彻底收敛锁定后，再由外部命令式外壳统一异步投射副作用，从根源上消灭回调递归重入与状态脑裂。
3. **公理三（仲裁、模态与策略三元分治）**：决策过程正交拆解为三层漏斗——**意图仲裁器**（解决“多源冲突听谁的”）、**宏观模态包络**（解决“当前处于什么互斥生存态”）、**声明式目标树**（解决“作业目标如何分步组合与断点续接”）。
4. **公理四（安全不变量正交否决）**：物理安全与防呆规则（如离地禁转刀盘/滚刷、充电禁行走、童锁禁本地按键）不散落在业务分支中，而是作为包裹在决策出口处的独立正交投影层（`SafetyShield`），拥有对一切上层意图的一票否决与强制覆写权。
5. **公理五（真机 / 仿真 / 回放边界同构）**：内核对运行环境完全无感——连接真实硬件端口即为**真机运行**，连接虚拟物理场与快进时钟即为**超倍速仿真**，连接历史检查点与事实账本即为**时光倒流排障**。

### 1.3 理想模型的纯架构伪代码契约

```text
# --- 1. 不可变领域原语 ---
type LogicalTime = Integer
type SequenceId  = Integer

union FactPayload =
    | UserCommand(source, cmd, params)          # 北向人机指令（按键/App/语音/预约/产测）
    | HardwareEvent(device, signal, value)      # 南向物理事实（悬崖/抬起/碰撞/电量/水位/雨水）
    | AlgoDigest(module, status, metrics)       # 算法状态摘要（定位等级/到达目标/受阻脱困请求）
    | TimeElapsed(now_us)                       # 逻辑时钟推进事实

record AtomicFact(seq: SequenceId, time: LogicalTime, payload: FactPayload)
record CapabilityProfile(category, traits, safety_rules, tree_registry)
record WorldState(version, logical_now, slices, active_mode, task_ctx, bt_cursor)

union EffectIntent =
    | DriveActuator(port, action)               # 驱动底盘/风机/刀盘/水泵/基站动作
    | CommandAlgo(module, goal)                 # 启停建图/下发导航目标/切换避障模式
    | PersistAtomic(key, snapshot)              # 请求原子落盘配置或任务断点
    | PublishStateDigest(dirty_slices)          # 推送增量权威状态视图（UI/灯效/语音/云影子）

# --- 2. 纯函数式确定性内核（零锁、零系统调用、零副作用） ---
module IdealKernel:
    pure fn step(prev: WorldState, fact: AtomicFact, profile: CapabilityProfile)
        -> (WorldState, List<EffectIntent>):

        s1 = WorldSlices.ingest(prev, fact)
        directive = Arbitrator.resolve(s1, fact, profile)
        (mode', mode_intents, ctx') = ModalHFSM.transit(s1.active_mode, s1.task_ctx, directive, s1)

        if ModalHFSM.runsGoalTree(mode'):
            (bt', bt_intents, ctx'') = GoalTree.tick(profile.tree_registry, s1.bt_cursor, ctx', s1)
        else:
            (bt', bt_intents, ctx'') = (GoalTree.idle(), [], ctx')

        candidate = s1 with { version: fact.seq, logical_now: fact.time,
                              active_mode: mode', task_ctx: ctx'', bt_cursor: bt' }
        raw_intents = concat(mode_intents, bt_intents)

        # 正交安全护栏终审：任何违背安全公理的意图被无条件剥离并覆写为安全保护意图
        return SafetyShield.project(candidate, raw_intents, profile.safety_rules)

# --- 3. 命令式外壳（真机、超倍速仿真、离线回放共用唯一驱动循环） ---
module ImperativeShell:
    fn run(init_state: WorldState, profile: CapabilityProfile, ports: BoundaryPorts, wal: FlightWAL):
        state = init_state
        seq   = state.version
        loop:
            (logical_t, payload) = ports.pollNextInputOrTimerTick()
            seq  = seq + 1
            fact = AtomicFact(seq, logical_t, payload)

            wal.appendFact(fact)
            if wal.shouldCheckpoint(fact):
                wal.appendCheckpoint(state)

            (next_state, safe_intents) = IdealKernel.step(state, fact, profile)
            state = next_state                      # 状态先行原子提交
            ports.flushAsyncEffects(safe_intents)   # 状态收敛后统一冲刷外部副作用
```

---

## 二、 工程实现总览：五层六边形架构与源码目录规划

下面我们将第一章的理想模型落地为现代 C++（推荐 C++17/20）工程架构。

### 2.1 中台内部五层严格单向依赖架构

中台内部强制划分为**自外向内单向依赖、职责正交**的五个工程层，严禁跨层反向调用：

```mermaid
flowchart TD
    subgraph L1["Layer 1: 输入通道层 (ingress/)"]
        R["非阻塞 Reactor (epoll/kqueue 封装) — 仅从 IPC/Pipe/FD 极速收包入环，零业务判断"]
    end

    subgraph L2["Layer 2: 并发无状态预处理层 (pipeline/)"]
        P["有界环形缓冲池 + 无状态线程池 — 仅做 CRC 校验、反序列化与格式清洗；禁读写状态、禁调物理时钟"]
    end

    subgraph L3["Layer 3: 六边形适配与定序端口层 (ports/ & sequencer/)"]
        InAdp["北向/南向协议翻译器 (App/语音/Matter/MCU/Algo -> 强类型 FactPayload)"]
        Clk["抽象时钟接口 IClockSource + 确定性最小堆定时器轮 (DeterministicTimerWheel)"]
        SeqB["定序归并屏障 ReorderBarrier — 消除多线程乱序，统一分配 seq_id 与 logical_time_us"]
    end

    subgraph L4["Layer 4: 零锁确定性决策大脑层 (brain/ - Single-Strand 唯一逻辑线程)"]
        WAL["黑匣子切面 FlightRecorder (环形内存缓冲 + 异步落盘队列：MCAP/WAL 事件流 + 周期 Checkpoint)"]
        BB["受控权威黑板 Blackboard (强类型分域 Slice + Single-Writer 令牌 + DirtyMask 增量追踪)"]
        Arb["唯一指令优先级仲裁器 CommandArbitrator (6 级矩阵裁决：抢占 / 排队 / 拒绝)"]
        HFSM["顶层宏观状态机 TopLevelHFSM (12 个互斥大模态 + 全局故障兜底)"]
        BT["执行层行为树引擎 BehaviorTreeRunner (按 CapabilityProfile 装配子树 + 断点上下文托管)"]
        Shield["硬编码安全护栏 SafetyShield (底层物理与防呆不变量终审过滤)"]
    end

    subgraph L5["Layer 5: 延迟执行与输出分发层 (executor/)"]
        Flush["队列化延迟输出总线 DeferredOutputBus (单步收敛后统一冲刷，根除信号槽同步重入)"]
        ActTrk["异步动作生命周期跟踪器 ActionTracker (监控南向 Running/Success/Failure/Timeout)"]
        OutPorts["纯虚南向端口：IChassisPort | INavigationPort | IPerceptionPort | IBaseStationPort | IPersistencePort | INorthReportPort"]
    end

    L1 --> L2 --> InAdp --> SeqB
    Clk -->|"到期转化为 TimerTick"| SeqB
    SeqB --> WAL --> BB --> Arb --> HFSM
    HFSM <-->|"激活 / 单拍抢占挂起"| BT
    BT <-->|"只读分域视图 / 产出意图"| BB
    HFSM & BT --> Shield --> Flush --> ActTrk --> OutPorts
```

### 2.2 标准源码目录结构规划（Repository Layout Blueprint）

为了在物理文件层面强制保证**“核心纯逻辑零硬件依赖、零 `#ifdef SIM` 宏污染”**，项目源码按如下结构组织：

```text
consumer-robot-arch/
├── CMakeLists.txt
├── doc/                                    # 架构调研报告、设计蓝图与子系统协议文档
├── core/                                   # 【核心纯逻辑静态库 libcbot_core：零 OS 网络/串口/物理时钟调用！】
│   ├── include/cbot/core/
│   │   ├── types/                          # AtomicFact, EventEnvelope, EffectIntent, ErrorCode 字典
│   │   ├── profile/                        # CapabilityProfile 能力特征结构体与校验器
│   │   ├── ports/                          # 六边形纯虚端口契约 (IClockSource, IChassisPort 等)
│   │   ├── sequencer/                      # ReorderBarrier 定序屏障与 DeterministicTimerWheel
│   │   ├── blackboard/                     # 分域强类型 Slice 定义、WriteToken 权限与快照序列化
│   │   ├── brain/                          # CommandArbitrator, TopLevelHFSM, BehaviorTreeRunner, SafetyShield
│   │   ├── executor/                       # DeferredOutputBus 延迟派发总线与 ActionTracker
│   │   └── recorder/                       # FlightRecorder 内存环形黑匣子与 Checkpoint 编解码接口
│   └── src/                                # libcbot_core 纯 C++ 实现（可在任意 Mac/Linux/ARM 秒级编译）
├── runtime/                                # 【通用运行外壳层：线程编排、对象池、持久化与进程看门狗】
│   ├── ingress_reactor/                    # 非阻塞 Reactor 与有界无锁 MPSC/SPSC 环形队列
│   ├── stateless_pipeline/                 # 并发反序列化与 CRC/Schema 预处理工作池
│   ├── persistence/                        # AtomicFileWriter (tmp -> fsync -> rename -> dir fsync)
│   └── watchdog/                           # 算法子进程心跳监控、崩溃安全刹停与分级自愈拉起器
├── adapters/                               # 【可插拔外部世界适配器：真机与仿真在此物理分家】
│   ├── real/                               # 真机嵌入式适配器（对接 Unix Socket IPC、串口桥、单调硬件时钟）
│   ├── sim_fast2d/                         # 二级 SIL：10x~100x 超倍速虚拟时钟 + 2D 几何/电量/基站模拟器
│   ├── sim_3d_bridge/                      # 三级 SIL：Gazebo / Isaac Sim 同步时钟与仿真话题桥接器
│   └── replay/                             # 一级 LogSim：历史黑匣子包事件回灌器与状态比对断言桩
├── profiles/                               # 【多品类与多 SKU 声明式资产库（不改源码扩展新机型）】
│   ├── vacuum_flagship_arm.yaml            # 旗舰扫地机（含上下水基站 + 机械臂）能力配置
│   ├── mower_rtk_dual_blade.yaml           # 户外双刀盘 RTK 割草机能力配置
│   ├── pool_cordless_sonar.yaml            # 无缆声呐泳池机能力配置
│   └── behavior_trees/                     # 模块化可复用行为树 XML 子树库
├── apps/
│   ├── cbot_mid_daemon/                    # 真机整机中台守护进程入口 main
│   ├── cbot_fast_sil_runner/               # CI 超倍速闭环回归测试运行器
│   └── cbot_replay_cli/                    # 现场故障包 3 秒 Checkpoint 恢复与单步排障命令行工具
└── tests/
    ├── unit/                               # 内核纯函数单元测试（零 Mock 负担，直接喂 Fact 断言 Intent）
    ├── scenarios_24h/                      # 等效 24 小时极端复合异常场景集（5 分钟内跑完）
    └── chaos_powerloss/                    # 随机断电 500 次与子进程强杀容错测试套件
```

---

## 三、 核心子系统具体实现规范

### 3.1 线程拓扑与零锁确定性内核契约

为适配消费级低成本 SoC（如双核/四核 Cortex-A35/A53/A55，256MB～512MB RAM）并杜绝锁竞争，整机中台进程严格限制为 **4 类固定职责线程**（启动期一次性创建，运行期零动态启停线程）：

| 线程名称 | 数量 | 实时调度建议 | 职责与禁令红线 |
| :--- | :--- | :--- | :--- |
| `io_reactor` | 1 | `SCHED_FIFO` 中高优 | `epoll_wait` 极速收包写入预分配 `RawFramePool`；**严禁解析大 JSON、严禁阻塞写文件** |
| `prep_worker` | 1～2 | `SCHED_OTHER` 普通 | 无状态反序列化与校验，附带输入通道到达序号送入 `ReorderBarrier`；**严禁访问 `Blackboard`** |
| `brain_strand` | **唯一 1 个** | `SCHED_FIFO` **最高优绑核** | 独占驱动 `IdealKernel`（定序出队 → 录内存环 → 黑板更新 → 仲裁 → HFSM/BT → 安全护栏 → 队列冲刷），单步耗时 **< 200μs**，**全程零业务 `mutex`** |
| `io_persist_bg` | 1 | `SCHED_OTHER` 低优 | 异步消费 `FlightRecorder` 落盘块与 `AtomicFileWriter` 持久化请求，**绝不阻塞 `brain_strand` 实时响应** |

#### 核心确定性单步调度 C++ 接口契约

```cpp
namespace cbot::core {

struct EventEnvelope {
    uint64_t seq_id{0};            // ReorderBarrier 赋予的全局严格单调递增序号
    uint64_t logical_time_us{0};   // IClockSource 统一注入的逻辑微秒时间戳
    uint32_t random_seed{0};       // 若涉及随机脱困角度，随信封显式注入确定性种子
    FactPayload payload;           // std::variant 强类型值对象，严禁携带裸指针或外部可变引用
};

class DeterministicBrainEngine final {
public:
    DeterministicBrainEngine(CapabilityProfile profile,
                             IClockSource& clock,
                             IFlightRecorder& recorder,
                             DeferredOutputBus& out_bus);

    // 唯一推进入口：仅在 brain_strand 单线程调用（或离线回放单步调用）
    void stepOneEvent(const EventEnvelope& ev) noexcept {
        // 1. 唯一录制切面：先记输入事件，周期性生成十余 KB 全量状态检查点
        recorder_.recordEvent(ev);
        if (recorder_.shouldTakeCheckpoint(ev.logical_time_us)) {
            recorder_.recordCheckpoint(ev.seq_id, ev.logical_time_us,
                                       hfsm_.serializeState(),
                                       bt_runner_.serializeState(),
                                       blackboard_.serializeSnapshot());
        }

        // 2. 分域受控更新权威黑板，并重置本拍脏字段掩码
        blackboard_.beginStep(ev.seq_id, ev.logical_time_us);
        fact_ingestor_.ingestToBlackboard(ev, blackboard_);

        // 3. 唯一指令仲裁器裁决（抢占 / 入挂起队列 / 拒绝并回报错误码）
        const ArbitrationResult arb = arbitrator_.evaluate(ev, blackboard_, profile_, raw_intents_);

        // 4. 顶层 HFSM 处理安全/故障父状态抢占与宏观模态跃迁
        hfsm_.step(arb, blackboard_, profile_, raw_intents_);

        // 5. 若当前模态允许执行策略树，响应式单拍 Tick 行为树
        if (hfsm_.isGoalTreeEnabled()) {
            bt_runner_.tickOnce(blackboard_, profile_, raw_intents_);
        }

        // 6. 硬编码正交安全护栏终审（离地停刀/停刷、童锁、水电互斥一票否决）
        safety_shield_.enforceInvariants(blackboard_.readView(), profile_, raw_intents_);

        // 7. 收集黑板脏分域摘要生成增量上报意图，提交状态并统一延迟冲刷外部输出
        if (blackboard_.hasDirtySlices()) {
            raw_intents_.push_back(MakeStateDigestIntent(blackboard_.exportDirtyDigest()));
        }
        blackboard_.commitStep();
        out_bus_.enqueueAndFlushAll(std::move(raw_intents_));  // 严禁槽函数同步回调重入本函数！
    }

private:
    CapabilityProfile profile_;
    Blackboard blackboard_;
    FactIngestor fact_ingestor_;
    CommandArbitrator arbitrator_;
    TopLevelHFSM hfsm_;
    BehaviorTreeRunner bt_runner_;
    SafetyShield safety_shield_;
    IFlightRecorder& recorder_;
    DeferredOutputBus& out_bus_;
    IntentBuffer raw_intents_;     // 预分配静态容量缓冲区，运行期零堆内存分配
};

} // namespace cbot::core
```

### 3.2 受控版本化权威黑板（Single-Writer SSOT Blackboard）实现规范

为彻底根治“黑板退化为谁都能改的全局变量垃圾场”以及“端云/UI 状态不一致脑裂”，黑板实现强制遵循**分域强类型切片（Typed Slices）+ 编译期写令牌（`WriteToken<SliceT>`）**机制：

| 黑板状态分域（Slice） | 核心字段示例 | **唯一合法写者（Single Writer）** | 典型只读消费者 |
| :--- | :--- | :--- | :--- |
| `ChassisSensorSlice` | 悬崖位图、碰撞、离地标志、倾角、雨水、水压、轮速过流 | `FactIngestor (Hardware)` | `SafetyShield`、`TopLevelHFSM`、BT 条件节点 |
| `PowerThermalSlice` | 电量 SOC、充放电电流、在桩触点态、电芯温度 | `FactIngestor (Power)` | `CommandArbitrator`、低电回充子树、OTA 准入器 |
| `CognitionMapSlice` | 定位质量等级（Fix/Float/Lost）、当前分区 ID、地图就绪态 | `FactIngestor (Algo)` | 选区校验器、定位退化恢复子树、北向地图摘要 |
| `StationActuatorSlice` | 清水/污水箱状态、集尘袋状态、机械臂位姿、刀盘转速态 | `FactIngestor (Station/Actuator)` | 基站自清洁子树、`SafetyShield` |
| `TaskSessionSlice` | 任务 ID、作业类型、已完成分区集、`TaskCheckpoint` 断点 | `TopLevelHFSM` & `BehaviorTreeRunner` | 断点持久化器、App 进度条上报器 |
| `FaultRegistrySlice` | 当前活跃故障码集合、最高故障等级、自愈重试计数 | `FaultManager` | `TopLevelHFSM`、声光告警器、售后诊断打包器 |

* **编译期只读隔离**：行为树普通条件节点与北向上报器仅能获取 `const BlackboardReadView&`，在 C++ 语法层面无法修改任何黑板字段；写入操作必须持有对应分域在初始化期签发的唯一 `WriteToken<SliceT>`。
* **增量脏标记（`DirtyMask`）**：每次分域字段实际发生值变化时自动置位 `uint64_t dirty_mask_`；每步结束时北向状态同步器只读取同一份黑板脏切片向 App/云端影子/灯效广播，确保整机内外状态 **100% 同源无脑裂**。

### 3.3 唯一指令仲裁矩阵、顶层 HFSM 与行为树协同设计

#### 1. 六级指令优先级统一仲裁矩阵

任何外部或内部触发源不得直接调用 `hfsm_.changeState()`，必须统一通过 `CommandArbitrator` 按如下 6 级静态矩阵裁决：

| 优先级 | 触发源分类 | 典型事件举例 | 仲裁裁决规则（Preempt / Queue / Reject） |
| :--- | :--- | :--- | :--- |
| **P0（最高）** | 物理人身安全红线 | 机身离地/抱起、侧翻、急停拍下、水下漏水告警 | **无条件单拍抢占（Preempt）**一切模态（含产测/OTA），立即触发硬件停刀/停刷/制动 |
| **P1** | 系统致命硬件/进程故障 | 轮毂堵转过流、激光雷达停转、SLAM 进程崩溃断连 | **立即抢占**当前作业转入 `Fault` 或安全自愈悬停态，冻结运动意图并保存当前任务断点 |
| **P2** | 本地物理直控与防呆锁 | 机身电源/回充实体按键（未开童锁时） | **抢占**远程指令与自动作业（切换暂停/回充）；若童锁激活则直接 **Reject** 并提示音反馈 |
| **P3** | 生存边界自主保护 | 电量跌破回充红线（如 <15%）、割草突遇大雨、污水箱满 | **抢占挂起**当前作业子树，自动写入 `TaskCheckpoint` 后切入 `Returning` 返航 |
| **P4** | 远程主动人机交互 | App 选区清扫/暂停、离线语音指令、Matter 房间调度 | 在 `Idle/Working/Paused` 态合法切换或更新参数；在 `OTA/Fault/P0` 态明确 **Reject（返回具体原因码）** |
| **P5（最低）** | 后台自治与排程请求 | 本地定时预约到点、充满电断点续扫触发、静默 OTA 请求 | 仅在 `Idle/Docked` 且非勿扰时段、电量达标时准入执行；冲突时自动 **Queue 延后**或放弃本次排程 |

#### 2. 顶层 HFSM 标准 12 模态流转设计

顶层状态机严控在 **12 个宏观互斥模态**，利用父状态 `OperationalSuperState` 统一收口低电、故障与急停跳转，杜绝子状态重复连线：

```mermaid
stateDiagram-v2
    [*] --> Booting
    Booting --> Idle : 自检通过 (离桩)
    Booting --> Docked : 自检通过 (在桩)
    Booting --> FactoryTest : 检测到产测治具信令

    state OperationalSuperState {
        Idle --> Working : 启动清扫/割草/洗池
        Docked --> Working : 出桩启动任务
        Working --> Paused : 用户暂停 / 短时中断
        Paused --> Working : 恢复作业
        Paused --> Idle : 超时取消
        Working --> Returning : 任务完成 / P3低电或避雨抢占 / 回洗拖布请求
        Paused --> Returning : 召回指令
        Returning --> Docked : 对桩/靠岸成功
        Docked --> SelfCleaning : 触发集尘/洗烘/基站自洁
        SelfCleaning --> Docked : 自洁完成或中止
        Idle --> Sleep : 静置超时低功耗休眠
        Sleep --> Idle : 按键 / 唤醒事件
    }

    Docked --> Upgrading : OTA准入通过 (在桩 + 电量达标 + 非作业态)
    Upgrading --> Booting : 升级完成重启 / 回滚恢复

    OperationalSuperState --> EmergencyStop : P0 离地/急停/倾翻抢占
    EmergencyStop --> Idle : 危险解除且人工确认复位

    OperationalSuperState --> Fault : P1 硬件/算法致命故障
    Fault --> Idle : 自愈成功 / 用户排障清除
```

#### 3. 行为树动态拼装与 `CapabilityProfile` 驱动规范

严禁在 C++ 代码中出现 `if (sku == "Ultra_Pro_Max")`！新机型接入只需提供一份如下结构的 `CapabilityProfile` 声明文件，由 `BehaviorTreeRunner` 按能力特征动态绑定子树：

```yaml
# profiles/vacuum_flagship_arm.yaml 示例
sku_id: "cbot_vac_s9_arm"
category: "VACUUM"
capabilities:
  has_auto_dust_collect: true
  has_hot_water_mop_wash: true
  has_robotic_arm_picker: true
  has_dual_blade_deck: false
safety_invariants:
  stop_actuators_on_lift: true
  max_tilt_deg: 25.0
  min_ota_battery_pct: 30
behavior_trees:
  working_main: "trees/vacuum/main_clean_with_arm.xml"
  returning_dock: "trees/common/smart_dock_retry.xml"
  self_cleaning: "trees/vacuum/station_hotwash_dry.xml"
```

---

## 四、 Simulation-First 三级仿真与秒级确定性回放实现规范

### 4.1 零 `#ifdef SIM` 时间与定时器虚拟化实现

1. **封杀直接系统时间调用**：`core/` 目录下禁止包含任何调用 `std::chrono::steady_clock::now()`、`gettimeofday()`、`std::this_thread::sleep_for()` 或 `epoll_wait` 超时硬编码逻辑。
2. **统一确定性时间轮（`DeterministicTimerWheel`）**：模块注册延时或周期任务全部通过 `timer_wheel.scheduleAfter(delay_us, TimerTag)` 注册在内核最小堆中。
   * **真机模式**：`RealClockAdapter` 根据最小堆堆顶到期时间设置底层 Linux `timerfd`，到期后生成 `EventEnvelope{TimerTick}` 送入定序队列；
   * **超倍速仿真模式**：`FastForwardClockAdapter` 在当前输入事件队列排空后，**不等待哪怕 1 微秒物理时间**，直接将虚拟时钟拨快跳跃至最小堆下一个最近定时器到期时刻 `next_due_us` 并立即弹出 `TimerTick`！这使得真实世界耗时 **24 小时的跨天定时预约 + 充电等待 + 多轮清扫回归测试可在数秒至数分钟内全速跑完**。

### 4.2 三级闭环仿真（SIL）工程装配矩阵

同一份 `libcbot_core.a` 静态库连接三组不同的 `adapters/`，构建完整的研发质量防线：

| 仿真层级 | 可执行目标 | 时钟源注入 | 南向端口适配器注入 | 核心工程用途与执行频次 |
| :--- | :--- | :--- | :--- | :--- |
| **L1 开环事件回放 (LogSim)** | `cbot_replay_cli` | `ReplayTraceClock` | `AssertionStubPorts`（只记录不外发） | **每次本地排障 / PR 必跑**：毫秒级回灌线上故障包，断言状态机输出意图序列 100% 符合预期 |
| **L2 轻量 2D 超倍速闭环 (Fast SIL)** | `cbot_fast_sil_runner` | `FastForwardClock` (10x～100x) | `Sim2DWorldPorts`（轻量运动学、耗电、基站水箱与故障注入器） | **每次 Git 提交 CI 门禁必跑**：5 分钟内并发跑通数百个长周期复合异常测试集（断网、抱起、卡困、低电续扫） |
| **L3 高保真全栈物理闭环 (3D SIL)** | `cbot_mid_daemon` + `sim_3d_bridge` | `SimSyncClock` (同步 `/clock`) | `Gazebo / Isaac Sim IPC Ports`（对接真实 SLAM 与 PnC 进程） | **每日夜间构建 / 发版前联调**：验证草地打滑、泳池水动力学爬壁、室内动态障碍物等全链路算法-中台耦合表现 |

### 4.3 `Checkpoint + Event WAL` 黑匣子格式与 3 秒故障恢复流程

#### 1. 紧凑二进制黑匣子流结构（兼容 MCAP 通道规范）

`FlightRecorder` 在内存中维护固定大小（如 8MB～16MB）的循环块缓冲区，包含三条标准记录通道：
* `/cbot/meta`（文件头单帧）：记录固件 `git_commit_sha`、`CapabilityProfile` 哈希指纹、初始全局随机数种子。
* `/cbot/checkpoint`（每 **30 秒** 或每次顶层 HFSM 模态跳变时写入一帧，约 **8KB～16KB**）：包含当前 `last_seq_id`、`logical_time_us`、HFSM 活跃状态栈、BehaviorTree 运行节点游标及 `Blackboard` 全分域二进制序列化镜像。
* `/cbot/events`（连续增量流）：记录经过定序屏障的每一个 `EventEnvelope`（单帧平均仅 32～128 字节，8MB 内存足以完整缓存数小时的纯控制事件流！）。

#### 2. 客诉/测试故障包 PC 端 3 秒秒级复现流程

1. 真机遇到 `Fault` 告警或用户点击 App“上传日志”时，`io_persist_bg` 线程将内存环形缓冲区快照采用 `zstd/lz4` 极速压缩落盘为单个 `.mcap` 诊断文件（通常仅 1～3 MB）。
2. 研发工程师执行：`cbot_replay_cli --bag issue_9527.mcap --seek-before-fault 15s --groot-pub`。
3. 工具校验 `git_commit_sha` 后，在毫秒级索引定位到故障前 15 秒最近的 `/cbot/checkpoint` 帧，调用 `brain.restoreFromCheckpoint()` **1 秒内还原完整内存现场**，随后按序单步喂入后续 `/cbot/events`，开发者可直接在 IDE 打断点观察变量、在 `Groot2` 查看行为树每拍跳变，或挂载 Linux `rr` 执行反向倒带（`reverse-next`）直达 Bug 根因！

---

## 五、 量产级可靠性、系统治理与硬性验收红线

### 5.1 内存有界、Flash 磨损保护与掉电绝对安全

1. **两阶段生命周期与零泄漏保证**：严格区分 `InitPhase`（完成配置解析、行为树节点注册、环形队列与 `SlabPool` 内存池一次性分配）与 `RunPhase`（核心事件循环禁止裸 `new/malloc`、禁止动态创建销毁线程与 FD），保障整机在充电座常驻待机数月 **RSS 内存曲线水平无爬升**。
2. **Flash 寿命管控**：高频变化的任务进度与传感器统计仅驻留内存或 `/dev/shm`（RAMDisk）；仅在用户修改配置、产生任务断点（`Returning` 挂起）、任务完结结算或关机前触发真实 Flash 写入。
3. **掉电原子持久化四步协议（`AtomicFileWriter`）**：针对电池耗尽关机、基站弹片接触不良瞬断或拔电源等恶劣工况，用户配置、定时排程、地图索引与 `TaskCheckpoint` 落盘必须强制执行：
   ```text
   Step 1: 写入同目录临时文件 <name>.tmp（结构：Magic + SchemaVer + Length + Payload + CRC32）
   Step 2: 调用 fsync(fd_tmp) 强制刷入物理存储介质并 close(fd_tmp)
   Step 3: 若旧正式文件 <name>.dat 存在且校验有效，硬链接/备份为 <name>.bak，随后执行 POSIX 原子 rename("<name>.tmp", "<name>.dat")
   Step 4: 打开父目录 fd 执行 fsync(fd_dir) 确保目录项元数据落盘
   （启动读取时若 .dat CRC 校验失败，自动无缝回退加载 .bak 并上报自愈埋点，杜绝配置清空或变砖）
   ```

### 5.2 断网自治、进程自愈、OTA 准入与工厂产测治理

* **100% 离线断网自治**：家庭路由器断电或户外 4G 无信号时，本地按键、离线语音、本地定时预约（由端侧 RTC + 中台调度驱动）、全套清扫/割草/泳池作业、回充及基站自清洁必须 **100% 正常闭环运作**；网络恢复后基于脏状态版本号与离线作业账本自动增量补传。
* **多进程看门狗与分级自愈**：`WatchdogSupervisor` 每 200ms 检测 SLAM、视觉、规划进程及 MCU 桥接心跳。一旦发现某算法子进程 Crash 或僵死，中台在 **< 20ms 内**先向 `IChassisPort` 下发安全刹停与关闭工作电机指令，随后尝试后台重启该子进程并恢复上下文（连续 3 次拉起失败再正式升格为持久 `Fault` 模态报修）。
* **OTA 业务准入与协同编排**：系统层负责下载验签与分区写入，但**能否开始升级必须由中台 `CommandArbitrator` 准入裁决**（强制校验：非作业/非自清洁态、稳定在桩充电、电量 ≥ 安全阈值如 30%、无 P0/P1 硬件险情），升级期间锁定运动输出并协调主控、MCU、基站子固件按序刷写与失败回滚。
* **原生内置工厂产测模态（`FactoryTest`）**：仅在启动期握手机械治具密钥后可进入该独立模态，临时旁路常规导航状态树，开放单点硬件直控诊断指令（单轮正反转、单颗悬崖/超声读值、基站水泵气密测试、水下深度计标定），确保产线测试代码与量产固件同源维护。

### 5.3 架构落地六大硬性验收标准（CI 自动化门禁指标）

以下指标直接转化为仓库 CI 静态扫描与自动化压测门禁，任一不达标禁止合入 `main` 主干：

| 验收维度 | 硬性可量化工程验收指标 |
| :--- | :--- |
| **1. 纯净边界隔离** | 静态扫描 `core/` 目录：包含 `sys/socket.h`、`termios.h`、硬件厂商 SDK 头文件及 `#ifdef SIM` 条件宏的代码行数为 **0**；直接调用系统物理时钟与 `sleep` 函数的行数为 **0**。 |
| **2. 零穿透 SKU 扩展** | 新增一款衍生机型（如裁剪机械臂或切换单/双刀盘），仅允许新增/修改 `profiles/` 配置与专用适配器，`core/` 与 `runtime/` 目录代码改动行数为 **0**。 |
| **3. 毫秒级安全抢占** | 在 CPU 80% 满载压测及弱网超时重连背景下，注入 P0 离地/急停/悬崖事件至 `IChassisPort` 收到停机指令的 P99 端到端延迟 **< 20ms**；同步回调重入次数为 **0**。 |
| **4. 超倍速 SIL 效率** | 在标准 4 核 CI 容器中，通过 L2 超倍速闭环仿真在 **5 分钟内** 100% 通过等效真实世界 **24 小时** 的复合异常回归用例集。 |
| **5. 秒级比特级回放** | 任意抓取的 `.mcap` 现场黑匣子包，在 PC 端从最近 Checkpoint 恢复现场耗时 **< 3 秒**，重演产出的每一步模态跳转、意图序列及黑板终态 CRC 与真机 **100% 一致**。 |
| **6. 长稳与断电容错** | 7×24h 极限压力循环下进程 RSS 内存零持续爬升、FD 句柄零泄漏；执行随机 `kill -9` 强杀算法子进程与随机掉电模拟 **500 次**，中台均安全刹停或自愈，持久化文件损坏率为 **0**。 |
