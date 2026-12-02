# 消费级机器人端侧整机中台：架构设计与工程实现规范

> [!IMPORTANT]
> **文档定位（What & How）**：本文档是 `consumer-robot-arch` 三文档体系中的**核心架构宪章与工程实现蓝图**，完整定义端侧业务中台的理论内核、内部五层架构、并发与状态契约、**HWA 轻量架构规范与基础接口参考**、**五大重点职能动态运转流程**、三级仿真回放体系及 CI 硬性验收标准。关于整机全局分层导览请参阅 [README.md](../README.md)，关于业界架构的三维度分类与选型论证请参阅 [端侧整机中台深度调研报告](middle-platform-architecture-report.md)。

---

## 导读：先用大白话看懂这个中台

> 在进入严谨的数学模型、C++ 接口和线程契约之前，先用 3 分钟通过大白话看懂：这个中台到底是怎么跑起来的、有什么特点、以及它和现实中常见的单线程量产中台到底差在哪。

### 导读.1 一句话概括

这个中台的本质，就是**“用单线程排号记账的方式做底子 + 用（大状态机 + 行为树 + 唯一黑板）写业务 + 外面加一层独立的 HWA 屏蔽不同机型的硬件差异”**。

### 导读.2 一条消息从进门到出门的 6 步

无论真机运行、电脑仿真还是故障回放，每一条外部消息进入中台大脑后，都严格走完下面这 **6 步**：

```mermaid
flowchart LR
    S1["1. 快慢分流进门\n急件(HWA硬件信号/进程崩溃)走快车道\nApp大JSON等走慢车道后台解析"]
    S2["2. 排号与记账\n唯一大脑线程优先取急件\n盖流水号并记入内存黑匣子"]
    S3["3. 更新唯一黑板\n把最新电量/传感/定位等\n写进对应专属格子(仅做脏标记)"]
    S4["4. 三步做决策\n① 仲裁器判听谁的(P0~P5)\n② 大状态机切大模式\n③ 行为树执行具体步骤"]
    S5["5. 过独立安检门\n检查离地/充电/童锁等底线\n违规动作当场拦截并改成停机"]
    S6["6. 异步发单出门\n状态定死后提交并进发送队列\n通知 HWA / 算法 / App 与屏幕"]

    S1 --> S2 --> S3 --> S4 --> S5 --> S6
```

### 导读.3 两个场景走一遍

* **场景 A（平时干活）**：App 发来一条“选区割草 JSON” → **第 1 步**后台慢车道线程把 JSON 解析成内部结构化指令 → **第 2 步**进入唯一大脑线程排号记账 → **第 3 步**更新命令输入 → **第 4 步**仲裁器看当前处于空闲态且电量充足，放行；大状态机切入 `Working（工作中）`；行为树开始执行“退桩 → 开刀盘 → 给导航下发目标区域” → **第 5 步**独立安检门检查“机器没被抬起、没开童锁”，放行 → **第 6 步**提交黑板状态，把“开刀盘”丢进发送队列发给 HWA、把“去目标区”发给导航算法、把“状态已变为工作中”同源推给 App 和机身屏幕。
* **场景 B（突发救命）**：慢车道刚好在解析一个体积很大的地图 JSON，同一毫秒用户把割草机拎起来了 → 外部 MCU 自己在 **5ms 内硬件断电停刀并锁存**，同时通过串口/USB 告诉 HWA → **第 1 步** HWA 走**快车道**直接插到最前面（完全不等那个慢 JSON！） → **第 2、3 步**大脑线程立刻拿到“机身离地 + 硬件已锁存”，写进传感器格子 → **第 4 步**仲裁器触发最高级 P0 抢占，大状态机直接切进 `EmergencyStop（急停态）`，行为树立刻挂起 → **第 5 步**安检门当场拦截掉所有残留的开电机/运动指令 → **第 6 步**发取消导航并触发声光告警。直到机器放回地面且人工按了确认键，中台才发解锁令牌给 HWA/MCU。

### 导读.4 五大核心特点

1. **单线程大脑、零业务锁、绝不回调重入**：核心决策永远在唯一一个高优先级线程里顺序执行，算完提交后才统一往外发，彻底告别死锁和“改了一半又被回调打断”。
2. **快慢分家，救命信号绝不堵车**：耗时的云端/App 大 JSON 拆包剥离到慢车道；HWA 安规信号和算法崩溃信号走快车道直奔大脑，再忙也能保证 `< 20ms` 响应。
3. **全机只有一块受控黑板（SSOT）**：每个数据格子只有一个合法写者，算完统一提交一次；App、云端、机身屏幕、语音灯效和行为树读到的永远是同一份状态，端云绝不打架。
4. **跨机型、跨品类不改核心代码**：不同机型的串口帧和外设差异被外面的 **HWA 层**挡住；扫地、割草、泳池以及高低配的流程差异，靠加载不同的 **`CapabilityProfile` 配置 + 行为树文件**解决。
5. **百倍速测试 + 3 秒复现现场 Bug**：大脑不直接读系统物理时钟、不直接碰串口/网络，测试时接入“快进假时钟 + 2D 模拟器”，5 分钟跑完 24 小时复合异常用例；线上出 Bug 拿回几 MB 黑匣子包，3 秒在电脑上 1:1 原样重演。

### 导读.5 和典型单线程量产中台差在哪

很多朋友会有疑问：“我们现在的量产中台（例如某量产割草机中台：ROS 1 单线程 `spin()` + 20Hz 定时 tick + 全局状态结构体 + 各模块 setter）也是单线程，也有一个集中存放状态的全局结构体，那和这里的设计到底差在哪？”

答案是：**那类实现已经做对了两大基础步——① 主逻辑单线程串行跑；② 用一个全局状态结构体和 setter 把状态集中存放（这已经算黑板的半成品）。** 本设计并不是推倒重来，而是在它的基础上收紧了 **“黑板 3 条规矩”** 和 **“单线程大脑 4 条纪律”**。

#### 表 1：规范黑板 vs 典型状态结构体（差在 3 条规矩）

| 规矩 | 典型单线程量产实现现状 | 本设计（规范黑板） | 解决什么问题 |
| :--- | :--- | :--- | :--- |
| **1. 每个字段谁能写** | 几十个文件都能调用状态 setter；仅“是否在桩”这一个字段就有十几处写入点（MCU、回充流程、多个退桩/回充任务、遥控等都在改），硬件触点实测与任务主观猜测混写覆盖 | **每个字段唯一写者（`WriteToken`）**。例如“是否在桩”只能由 HWA 上报的充电触点事实写入；任务只能表达推测，不能改写客观事实 | 现场出现“不在桩却显示在桩”时，写入源唯一可追，不再互相覆盖 |
| **2. 写入何时生效、是否同步外发** | setter 当场生效并立刻连锁同步广播心跳、触发回调，个别 setter 甚至同步写盘；一个事件连改两个字段就会发两次，第一次发出的是改了一半的中间态 | 一轮处理中途只做**脏标记（`DirtyMask`）**；整轮结束后**统一提交一次**、生成唯一状态摘要异步发送，写盘交给后台线程 | 根除 App 界面状态闪烁、回调嵌套重入，以及写盘卡死主循环 |
| **3. 是否装下全部决策状态** | 不少可变状态仍散落在各模块内部（如缓存的 MCU 版本、对时状态、中断边沿缓存、定时器计数），全局结构体代表不了全部现场 | 所有影响决策的可变状态全部收进 **`KernelState`**（含黑板、状态机、行为树游标、动作跟踪器、定时器表等） | 能完整拍快照、完整恢复，回放不跑偏 |

#### 表 2：严格单线程大脑 vs 宽松单线程（差在 4 条纪律）

打个比方，同样是**办公室里只有 1 个人办事**：典型实现是“电话一响就接、边接边改白板、边接边打外线、时不时抬头看墙上的挂钟、没留存档”；本设计则是同一个人守住 **4 条纪律**：

| 纪律 | 典型单线程量产实现现状 | 本设计（单线程 + 4 条纪律） | 解决什么问题 |
| :--- | :--- | :--- | :--- |
| **1. 输入事件化，一次处理完一件** | 各个回调里直接改状态、直接调其他模块，主业务靠 20Hz tick 轮询推进 | 所有输入（HWA 帧、App 指令、算法回执、定时到期）都变成标准事件进队列，由 `stepOneEvent` 一次算完 | 入口唯一，因果链条清晰可控 |
| **2. 时间也是输入，逻辑里不读系统时钟** | 业务逻辑中有几十处直接读系统物理时钟（`steady_clock`/`system_clock`/`time()`），或按 tick 次数算超时 | 核心逻辑严禁直接读系统时钟，“时间推进”本身就是一个输入事件 | 能零等待**百倍速仿真**，回放时用的是录下来的时间而不是电脑当前时间 |
| **3. 处理中途不对外动作，算完统一发** | 处理中途直接 `publish`、同步回调或同步写文件 | 算的过程中只记草稿清单，状态提交后再统一丢进异步发送队列 | 杜绝重入和中间态外泄，发送拥堵绝不反压卡死大脑 |
| **4. 二进制记录输入事件本身** | 主要靠文本日志（`ROS_INFO`），事后靠人工读日志猜发生了什么 | 内存黑匣子记录每条定序事件，并定期存完整 `KernelState` 快照（Checkpoint） | 线上疑难 Bug 3 秒在电脑上**1:1 原样重演**、单步调试 |

> **一句话总结**：这 3 条黑板规矩和 4 条线程纪律是连在一起的——只要还有一处直接读系统时钟、或者有一份状态没进快照，回放就会跑偏。是在现有单线程框架上把规矩立严，而不是另起炉灶。

### 导读.6 术语白话对照表

| 专业术语 | 一句话白话 |
| :--- | :--- |
| **SSOT / 黑板（Blackboard）** | 整机唯一一张公共状态内存表，分成电池、传感、定位、任务等格子，大家只读这一份，不私藏副本 |
| **WriteToken（单写者令牌）** | 每个状态格子的“唯一写权限钥匙”，编译期锁死只有唯一负责人能改，别人只准看 |
| **DirtyMask（脏标记掩码）** | 记录这一轮处理中哪些格子真的变了，结束时只把变了的部分增量发给 App 和屏幕 |
| **KernelState** | 大脑全部可变数据的“总账本”（黑板 + 状态机 + 行为树游标 + 动作表 + 定时器表），拍一张快照就能完整恢复现场 |
| **Active Object（主动对象）** | 只有一个单线程主人管账、别人只能往它门口信箱投事件纸条的模式，天然不用互斥锁 |
| **Event Sourcing / WAL** | 像银行流水账一样，按顺序把每条进入大脑的事件原原本本记下来，用来事后重算回放 |
| **Checkpoint（检查点快照）** | 每隔 30 秒拍一张 `KernelState` 全家福，回放时不用从开机第一秒重头算，直接从出事前最近一张照片接着跑 |
| **HFSM（分层有限状态机）** | 管“整机现在处于哪个互斥大模式”（比如待机、工作中、急停、升级），数量严格控制在十几个 |
| **行为树 BT（Behavior Tree）** | 把“工作中具体先干啥、遇到障碍怎么脱困、低电怎么挂起”画成一棵树形配置，换机型只需换树配置 |
| **CapabilityProfile** | 每款机器的“能力说明书”（有没有机械臂、几个刀盘、离地算不算急停），启动时读入，消灭代码里的 `if-else` |
| **SafetyShield / VetoReport** | 出口最后一道独立安检门（违者一票否决）和安检拦截回执单（立刻通知行为树动作被拦了，别傻等超时） |
| **快慢双通道（Dual-Lane）** | 硬件急停和崩溃信号走 VIP 快车道插队直通大脑，App 大体积 JSON 走后台慢车道慢慢拆包，互不堵车 |
| **Port / Adapter（六边形端口）** | 给大脑装的“通用插座”：真机插 HWA 插头，测试插 2D 模拟器插头，回放插历史录像插头，大脑一行代码不改 |
| **HWA（硬件抽象层）** | 跑在 SoC 上的“硬件翻译官”：把不同机型千奇百怪的 MCU 串口/USB 协议帧翻译成统一的普通话接口 |
| **L1 / L2 / L3 SIL（仿真级别）** | 注意：**这里的 L1/L2/L3 指仿真测试的三个级别**（L1 历史回放、L2 百倍速 2D 仿真、L3 3D 物理仿真），**不是**整机硬件分层 |
| **ActionTracker（`action_id / epoch`）** | 异步动作小管家：给每次发给导航/HWA 的长任务编个号和时代印记，过期取消的旧回执一律作废防串台 |

---

## 零、 整机架构坐标与跨品类同源定位

### 0.1 SoC 分层坐标与外部交互契约

端侧业务中台作为独立守护进程（`cbot_mid_daemon`）运行在 **SoC 应用软件层 · 软件块** 中，严格遵守如下跨层隔离边界：

| 交互对象（所属层级） | 职责范畴（非中台范畴） | 与端侧业务中台的边界契约 |
| :--- | :--- | :--- |
| **SoC · 软件块 · HWA 层**（同块下层，独立进程） | 屏蔽跨机型 MCU 数据帧差异与板级外设差异，统一暴露标准化底盘、执行器、BMS、安规传感、按键/灯效及高频 IMU 数据 | 中台通过南向纯虚 Port 对接 HWA 标准抽象通道；中台核心**零串口/USB/寄存器/机型裸帧协议耦合**（详见第四章轻量规范） |
| **SoC · 算法块**（同层并列，独立进程群） | SLAM / RTK-VIO / 水下航位推算、AI 视觉与声呐感知、全局与局部规划控制（PnC） | 独立进程隔离；图像/点云/高频 IMU/栅格地图在 HWA 与算法间走 **SHM 零拷贝旁路**直传，中台仅管控生命周期、任务目标与状态摘要 |
| **SoC · 系统基座服务层**（下层平台底座） | MQTT / IoT 云端通信管道、BLE 通信服务、Wi-Fi/4G 网络管理守护进程、OTA 下载验签与分区刷写基座 | 负责传输链路与刷写执行；中台核心**零 Socket / 网络协议栈耦合**，仅处理归一后的业务指令、状态同步及 OTA 业务准入编排 |
| **SoC · 通用驱动层 & Linux OS/BSP**（底层硬件底座） | 裁剪版 Linux 内核、设备树（DTS）、Wi-Fi/4G/BLE/UART/USB/相机/雷达基础驱动 | 提供实时调度（`SCHED_FIFO`）、`pidfd`、硬件看门狗与可靠文件系统支持；中台业务核心完全不直接调用驱动接口 |
| **外部并行域 · MCU 电控芯片**（物理并行芯片） | 电机/风机/刀盘/水泵实时 PID、BMS 电池管理、底层传感器采样、**< 5ms 硬件级条件反射急停** | 通过 **UART 串口 / USB** 与 SoC 的 HWA 层交互；承担第一道硬实时执行与物理急停锁存，由中台负责全局状态收敛与解锁握手 |

### 0.2 跨品类同源复用机制

同一套中台核心库（`libcbot_core`）无差别支撑**扫地机器人、无边界割草机器人、智能泳池机器人**三大品类及全档位衍生 SKU，底层内核、黑板、仲裁、安全护栏、回放与仿真机制 **100% 同源复用**，仅通过 `CapabilityProfile` 与行为树资产分化品类业务特征：

* **扫地机器人配置包**：侧重高频用户交互打断（划区/指哪扫哪/参数热调）、全能基站（集尘/热水洗布/补水排污/热风烘干）与外扩机构（机械臂、底盘抬升）多步握手，以及中途回洗/回充后的无损断点续扫。
* **割草机器人配置包**：侧重多草坪跨通道拓扑调度、蓝牙遥控示教建边界（`Teleop` + Deadman 保护）、定位等级退化仲裁（RTK Fix → Float → VIO 短时盲走 → 原地驻留）及严苛安规停刀锁存（对齐 IEC 60335-2-107）。
* **泳池机器人配置包**：侧重水下离线自治与三维阶段流转（入水自检 → 排气下潜 → 池底 → 爬壁 → 水线 → 靠壁待人工捞起 → 出水后干燥充电结算）；通过策略配置将“出水被提起”映射为正常捞起结束而非陆地离地急停，将“舱内进水”映射为不可自动复位的永久故障。

---

## 一、 第一性理想架构模型与核心理论契约

> **白话版**：这一章用数学公式和伪代码把“排号 → 算状态做决策 → 过安检门 → 统一发单”这个核心过程写严谨，确立后面所有 C++ 工程代码必须遵守的 5 条铁律。

### 1.1 第一性原则本质公式

剥离具体语言、中间件与硬件表象，端侧业务中台的本质是一个运行在离散逻辑时间轴上的**受安全不变量约束的确定性状态转换自动机（Safety-Constrained Deterministic State Transducer）**：

$$\text{State}_{k},\; \text{RawIntents}_{k} = \mathcal{F}_{\text{pure}}\big(\text{State}_{k-1},\; \text{Fact}_{k},\; \text{Profile}\big)$$

$$\text{SafeState}_{k},\; \text{SafeIntents}_{k},\; \text{Vetoes}_{k} = \mathcal{G}_{\text{shield}}\big(\text{State}_{k},\; \text{RawIntents}_{k},\; \text{Profile}\big)$$

其中 $\text{Vetoes}_{k}$ 是安全护栏产生的**结构化否决审计记录**——当上层业务意图越界时，安全护栏不仅裁剪/覆写输出意图，还同步在 $\text{SafeState}_{k}$ 中闭合通知动作跟踪器与故障审计切片，彻底避免“命令已被拦截但策略树仍在盲等超时”的内部状态分裂。

### 1.2 支撑理想模型的五大架构公理

1. **公理一（双轨时间与全序因果）**：单调逻辑时间 `TimeElapsed` 驱动一切内部计时与超时；墙上时间 `WallClockSync`（UTC + 时区/DST）同样作为显式不可变输入事实驱动本地预约与勿扰时段。一切外部并发刺激在跨入决策大脑唯一入口的瞬间，被坍缩为全局严格单调全序的原子事实流（`AtomicFact`）。
2. **公理二（纯演算内核与命令式外壳分离）**：内核所有可变状态严格收敛进**唯一可序列化根状态（`KernelState`）**；单步演化先在无锁、无 I/O 的真空中算完新状态与声明式意图集，待新状态原子提交并按需写入检查点后，再由外部外壳统一非阻塞异步投射副作用，彻底消灭回调重入与端云脑裂。
3. **公理三（仲裁、模态与策略三元正交分治）**：决策过程严格分层——**意图仲裁器**裁决“多源冲突听谁的”、**跨品类宏观 HFSM** 界定“互斥生存模态边界”、**轻量无状态行为树**负责“活跃任务如何分步组合、单拍抢占与断点续接”。
4. **公理四（正交安全否决与硬件锁存协同）**：物理安全与防呆规则集中于出口正交层 `SafetyShield` 实施一票否决与审计回传，并与 MCU 端 `< 5ms` 硬件条件反射急停形成“硬件先停锁存 ↔ 中台收敛并显式解锁”的双重纵深防线。
5. **公理五（真机 / 仿真 / 回放边界同构）**：中台核心对运行环境完全无感，零 `#ifdef SIM` 宏污染，仅靠外层端口装配切换真机运行、百倍速 2D 闭环仿真、3D 物理仿真与秒级历史故障回放。

### 1.3 理想模型纯架构伪代码契约

```text
# --- 1. 不可变领域原语 ---
type LogicalTimeUs = Integer                    # 严格单调逻辑微秒时间戳
type SequenceId    = Integer                    # 全局严格单调因果序号

union FactPayload =
    | UserCommand(cmd_id, source, cmd, params)  # 北向人机指令（携带幂等 cmd_id）
    | HardwareEvent(device, signal, value)      # 来自 HWA 的标准物理/安规/锁存事实
    | AlgoDigest(module, action_id, status)     # 来自算法块的状态摘要与异步动作回执
    | ProcessHealth(proc, state)                # Watchdog 进程退出 / 心跳健康事实
    | TimeElapsed(now_us)                       # 单调逻辑时钟推进与定时器到期事实
    | WallClockSync(utc_s, tz_offset_s, valid)  # 墙上时钟与时区校准事实（预约/DND/NTP）

record AtomicFact(seq: SequenceId, time: LogicalTimeUs, payload: FactPayload)
record CapabilityProfile(category, traits, safety_policy, tree_registry)

# 单一聚合根状态：内核一切可变状态 100% 收敛于此，确保 Checkpoint 零遗漏恢复
record KernelState(
    last_seq_id: SequenceId,
    logical_now: LogicalTimeUs,
    blackboard_slices,                          # 分域单一写者权威黑板（含 ClockWallSlice）
    hfsm_state,                                 # 顶层宏观状态机活跃状态栈
    bt_runtime_state,                           # 无状态行为树的外置运行态游标/计数/截止时刻表
    action_tracker_state,                       # 在途异步动作表（含 action_id/epoch 与状态）
    timer_wheel_state,                          # 已注册待触发逻辑定时器表
    arbitrator_queue,                           # 挂起/延后指令队列
    ingestor_filter_state                       # 传感器去抖与边沿滤波状态
)

# --- 2. 纯函数式确定性内核（零锁、零系统调用、零外部副作用） ---
module IdealKernel:
    pure fn step(prev: KernelState, fact: AtomicFact, profile: CapabilityProfile)
        -> (KernelState, List<EffectIntent>):

        s1 = FactIngestor.ingest(prev, fact)
        (s2, directive, arb_intents) = Arbitrator.resolve(s1, fact, profile)
        (s3, mode_intents)           = ModalHFSM.transit(s2, directive, profile)
        (s4, bt_intents)             = GoalTree.tickIfEnabled(s3, profile)

        merged_intents = IntentMerger.coalesce(arb_intents, mode_intents, bt_intents)

        # 正交安全护栏终审：裁剪/覆写越界意图，并将 VetoReport 同步回填至动作跟踪器与审计切片
        (safe_state, safe_intents, vetoes) = SafetyShield.enforce(s4, merged_intents, profile)
        final_state = safe_state with { last_seq_id: fact.seq, logical_now: fact.time }
        final_intents = appendDirtyStateDigest(safe_intents, final_state)

        return (final_state, final_intents)

# --- 3. 命令式外壳（真机 / 仿真 / 回放共用唯一驱动循环） ---
module ImperativeShell:
    fn run(init_state: KernelState, profile: CapabilityProfile, ports: BoundaryPorts, wal: FlightWAL):
        state = init_state
        seq   = state.last_seq_id
        loop:
            # 优先排空实时快通道，再消费非实时慢通道与逻辑定时器
            (logical_t, payload) = ports.pollNextPrioritizedInputOrTick()
            seq  = seq + 1
            fact = AtomicFact(seq, logical_t, payload)

            # 1. 先记输入事实 WAL
            wal.appendFact(fact)

            # 2. 纯内核单步推演并原子提交新状态 State_k
            (next_state, safe_intents) = IdealKernel.step(state, fact, profile)
            state = next_state

            # 3. 状态提交后再按需写 Checkpoint：确保 Checkpoint(last_seq_id=k) 精确对应 State_k！
            if wal.shouldCheckpoint(fact, state):
                wal.appendCheckpoint(state)

            # 4. 状态彻底收敛后，非阻塞异步投射外部副作用（绝不阻塞或重入内核）
            ports.enqueueAsyncEffects(safe_intents)
```

---

## 二、 端侧中台内部五层六边形架构与目录规划

> **白话版**：这一章把理想模型翻译成具体的软件零件和代码目录——外部消息如何分快慢两路进来、在哪排队、大脑放哪、仿真和真机适配器怎么物理隔离。

### 2.1 中台内部五层单向依赖架构（快慢双通道 + 零锁确定性内核）

为彻底根除“低优先级多线程解析 + 全链路重排”带来的**优先级反转与 P0 队头阻塞**，中台内部采用**快慢双通道隔离 + 大脑唯一入口统一定序**的五层六边形架构：

```mermaid
flowchart TD
    subgraph L1["Layer 1: 快慢双通道非阻塞输入层 (ingress/)"]
        FastIn["实时快通道 io_rt_fast (SCHED_FIFO 中高优)\n直收 HWA 标准硬件帧 / Watchdog pidfd / Algo 轻量摘要\n零复杂解析、直接入高优无锁 SPSC 环"]
        SlowIn["非实时慢通道 io_north_slow (SCHED_OTHER)\n异步解析大体积 App / MQTT / Matter JSON 与配置报文\n解析完成后入普通有界队列"]
    end

    subgraph L2["Layer 2: 六边形协议适配与双轨时钟层 (ports/ & clock/)"]
        Adp["北向/南向无状态翻译器 -> 强类型 FactPayload"]
        Clk["IClockSource 单调逻辑钟 + DeterministicTimerWheel\n+ WallClockSync 墙上时间注入 (预约/DND/NTP)"]
    end

    subgraph L3["Layer 3: 大脑入口定序与时光账本切面 (sequencer/ & recorder/)"]
        Seq["brain_strand 唯一入口定序器\n优先排空快通道 -> 消费慢通道与时钟节拍\n统一赋予单调 seq_id 与 logical_time_us"]
        WAL["FlightRecorder 唯一黑匣子切面\n先录 Event WAL -> 单步提交后再周期录完整 KernelState Checkpoint"]
    end

    subgraph L4["Layer 4: 零锁确定性决策大脑层 (brain/ - Single-Strand 唯一最高优绑核线程)"]
        KS["单一聚合根状态 KernelState\n(受控单一写者 Blackboard + HFSM + BtRuntimeState + ActionTracker + TimerWheel)"]
        Arb["1. 唯一指令优先级仲裁器 CommandArbitrator (6 级矩阵 + 幂等 cmd_id)"]
        HFSM["2. 跨品类泛化顶层 HFSM (宏观互斥模态 + 父状态异常兜底)"]
        BT["3. 轻量无状态行为树引擎 BehaviorTreeRunner (CapabilityProfile 动态装配)"]
        Shield["4. 正交安全护栏 SafetyShield (一票否决 + VetoReport 回填闭环)"]
    end

    subgraph L5["Layer 5: 延迟非阻塞输出分发层 (executor/)"]
        Merge["IntentMerger 单拍冲突合并去重 + DeferredOutputBus 延迟冲刷"]
        TxQ["有界无锁 TX 队列 (P0 停机保留专用槽位永不丢弃) -> io_tx_flusher 异步刷出"]
        OutPorts["纯虚输出端口：IHwaChassisPort | INavigationPort | IPerceptionPort | IStationPort | IPersistencePort | INorthReportPort"]
    end

    FastIn --> Adp
    SlowIn --> Adp
    Adp --> Seq
    Clk -->|"TimeElapsed / WallClockSync"| Seq
    Seq --> WAL --> KS --> Arb --> HFSM
    HFSM <-->|"激活 / 单拍抢占挂起"| BT
    Arb & HFSM & BT --> Merge --> Shield
    Shield -->|"VetoReport 回填闭环 + 提交状态"| KS
    Shield -->|"安全意图集 + 脏状态摘要"| TxQ --> OutPorts
```

### 2.2 标准源码目录规划（Repository Layout Blueprint）

```text
consumer-robot-arch/
├── CMakeLists.txt
├── README.md
├── doc/                                    # 架构调研报告、设计蓝图与子系统规范文档
├── hwa_spec/                               # 【轻量 HWA 接口契约定义：跨中台与 HWA 共享的稳定消息/接口头文件】
│   └── include/cbot/hwa/
│       ├── hwa_chassis_types.hpp           # 底盘控制意图、状态遥测、硬件安全锁存契约
│       ├── hwa_power_system_types.hpp      # BMS 电池、电源控制、设备身份/MCU 版本/产测触发
│       └── hwa_sensor_hmi_types.hpp        # 按键/安规传感/环境事件/灯效指示与算法高频旁路元数据
├── core/                                   # 【中台核心纯逻辑静态库 libcbot_core：零 OS/网络/串口/物理时钟/堆分配】
│   ├── include/cbot/core/
│   │   ├── types/                          # StaticVector, FixedString, EventEnvelope, EffectIntent, ErrorCode
│   │   ├── profile/                        # CapabilityProfile 能力特征结构体与校验器
│   │   ├── ports/                          # 六边形纯虚端口契约 (IClockSource, IHwaChassisPort 等)
│   │   ├── state/                          # KernelState 单一聚合根、分域 Slice、WriteToken 权限与序列化
│   │   ├── timer/                          # DeterministicTimerWheel 逻辑时间轮与 WallClock 排程评估器
│   │   ├── brain/                          # CommandArbitrator, TopLevelHFSM, StatelessBT, SafetyShield
│   │   ├── executor/                       # IntentMerger, ActionTracker (action_id/epoch), DeferredOutputBus
│   │   └── recorder/                       # FlightRecorder 内存环形黑匣子与 Checkpoint 编解码接口
│   └── src/                                # libcbot_core 纯 C++17/20 实现（Mac/Linux/ARM 毫秒级编译）
├── runtime/                                # 【通用运行外壳层：5 线程编排、对象池、A/B 原子落盘与双向看门狗】
│   ├── ingress/                            # 快慢双通道 Reactor 与无锁 SPSC/MPSC 环形缓冲
│   ├── tx_flusher/                         # 非阻塞有界 TX 冲刷线程与背压策略
│   ├── persistence/                        # ABSlotAtomicWriter (A/B 双槽 Ping-Pong + gen_seq + CRC32)
│   └── watchdog/                           # pidfd 瞬时崩溃感知、心跳监测、分级自愈与 /dev/watchdog 喂狗
├── adapters/                               # 【可插拔外部世界适配器：真机与各级仿真在此物理分家】
│   ├── real_hwa_ipc/                       # 真机适配器（对接 HWA 进程、算法 IPC、系统基座服务与硬件时钟）
│   ├── sim_fast2d/                         # L2 仿真：10x~100x 快进虚拟钟 + 2D 运动学/电量/基站/故障注入桩
│   ├── sim_3d_bridge/                      # L3 仿真：Gazebo / Isaac Sim 同步时钟与仿真话题桥接
│   └── replay/                             # L1 回放：.mcap 黑匣子事件回灌器与 Checkpoint 等价性断言桩
├── profiles/                               # 【跨品类多 SKU 声明式配置资产（零源码改动扩展衍生机型）】
│   ├── vacuum_flagship_arm.yaml
│   ├── mower_rtk_dual_blade.yaml
│   ├── pool_cordless_sonar.yaml
│   └── behavior_trees/                     # 声明式行为树拓扑配置文件
├── apps/
│   ├── cbot_mid_daemon/                    # 真机端侧中台守护进程入口
│   ├── cbot_fast_sil_runner/               # CI 超倍速闭环回归测试运行器
│   └── cbot_replay_cli/                    # 现场故障包 3 秒 Checkpoint 恢复与单步排障工具
└── tests/
    ├── unit/                               # 内核纯单测 + operator new 零分配守卫 + Checkpoint 等价性测试
    ├── scenarios_24h/                      # 等效 24 小时复合异常场景集（含 NTP 跳变/跨零点/断网/续扫）
    └── chaos_powerloss/                    # 随机断电 500 次与算法子进程 kill -9 混沌容错测试
```

---

## 三、 端侧中台核心子系统工程实现规范

> **白话版**：这一章是中台大脑的“详细施工图”，具体规定 5 个固定线程怎么分工、黑板写权限如何编译期锁死、6 级仲裁怎么抢占、13 个大模式如何流转以及安全护栏怎么和 MCU 握手。

### 3.1 线程拓扑与零锁确定性内核契约

为适配主流消费级 Linux SoC（双核/四核 Cortex-A35/A53/A55，256MB～512MB RAM）并保证 P0 毫秒级实时抢占，中台进程严格固定为 **5 类职责正交的线程**（启动期一次性创建，运行期零动态启停）：

| 线程名称 | 数量 | 实时调度策略 | 核心职责与禁令红线 |
| :--- | :---: | :--- | :--- |
| `io_rt_fast` | 1 | `SCHED_FIFO` 中高优 | `epoll_wait` 极速收取 HWA 标准硬件帧、Watchdog `pidfd`/心跳、算法轻量摘要与逻辑 `timerfd`，写入快通道无锁 SPSC 队列；**严禁解析大 JSON、严禁阻塞写盘** |
| `io_north_slow` | 1 | `SCHED_OTHER` 普通 | 异步处理北向大体积 App/MQTT/Matter JSON 解析与字段清洗，转成强类型 `FactPayload` 后投递慢通道有界队列；**严禁访问 `KernelState`、绝不阻塞快通道** |
| `brain_strand` | **唯一 1 个** | `SCHED_FIFO` **最高优绑核** | 优先排空快通道、再消费慢通道，统一赋 `seq_id` 与 `logical_time_us`，独占执行 `DeterministicBrainEngine::stepOneEvent`；单步 **< 200μs**，**全程零业务互斥锁、零阻塞 I/O、零堆分配** |
| `io_tx_flusher` | 1 | `SCHED_FIFO` 中优 | 异步消费 `DeferredOutputBus` 的有界 TX 队列并写入 HWA/Algo/系统基座 IPC；确保下游满缓冲或挂起时**绝不反压卡死 `brain_strand`** |
| `io_persist_bg` | 1 | `SCHED_OTHER` 低优 | 异步消费 `FlightRecorder` 落盘块压缩（限流配额）及 `ABSlotAtomicWriter` 持久化请求，**绝不抢占实时线程** |

#### 核心确定性单步调度 C++17/20 接口契约

```cpp
namespace cbot::core {

struct EventEnvelope {
    uint64_t seq_id{0};            // brain_strand 入口赋予的全局严格单调递增序号
    uint64_t logical_time_us{0};   // IClockSource 注入的单调逻辑微秒时间戳
    uint32_t random_seed{0};       // 涉及随机脱困策略时显式注入确定性种子
    FactPayload payload;           // 定长值语义 std::variant（内含 FixedString / StaticVector，零堆分配）
};

class DeterministicBrainEngine final {
public:
    DeterministicBrainEngine(CapabilityProfile profile,
                             IFlightRecorder& recorder,
                             DeferredOutputBus& out_bus);

    // 唯一推进入口：仅在 brain_strand 单线程（或离线回放器）调用，全程 noexcept 且零堆分配
    void stepOneEvent(const EventEnvelope& ev) noexcept {
        raw_intents_.clear();
        veto_reports_.clear();

        // 1. 先记录输入事实 WAL（保证回放顺序 100% 唯一）
        recorder_.recordEvent(ev);

        // 2. 分域受控更新权威黑板（含去抖状态、WallClockSlice 及 ActionTracker 回执处理）
        state_.blackboard.beginStep(ev.seq_id, ev.logical_time_us);
        fact_ingestor_.ingest(ev, state_);

        // 3. 统一指令仲裁器裁决（6 级矩阵 + 幂等 cmd_id 应答）
        const ArbitrationDirective dir = arbitrator_.evaluate(ev, state_, profile_, raw_intents_);

        // 4. 顶层跨品类 HFSM 处理安全/故障父状态跃迁与互斥生存态切换
        hfsm_.step(dir, state_, profile_, raw_intents_);

        // 5. 若当前模态允许执行策略树，响应式单拍 Tick 轻量无状态 BT
        if (hfsm_.isGoalTreeEnabled(state_.hfsm_state)) {
            bt_runner_.tickOnce(state_, profile_, raw_intents_);
        }

        // 6. 单拍意图冲突合并与去重（同执行器按最高优先级/终态合并）
        intent_merger_.coalesceInPlace(raw_intents_);

        // 7. 正交安全护栏终审：裁剪/覆写违规意图，并生成 VetoReport 回填闭环
        safety_shield_.enforceInvariants(state_.blackboard.readView(), profile_,
                                         raw_intents_, veto_reports_);
        if (!veto_reports_.empty()) {
            // 立即将遭拦截动作置为 VetoedBySafety 通知 BT，并记录安全审计切片
            action_tracker_.applySafetyVetoes(veto_reports_, state_.action_tracker);
            fault_manager_.recordSafetyVetoes(veto_reports_, state_.blackboard);
        }

        // 8. 生成增量脏分域上报意图，原子提交本拍状态 State_k
        if (state_.blackboard.hasDirtySlices()) {
            raw_intents_.push_back(MakeStateDigestIntent(state_.blackboard.exportDirtyDigest()));
        }
        state_.last_seq_id = ev.seq_id;
        state_.logical_now = ev.logical_time_us;
        state_.blackboard.commitStep();

        // 9. 状态提交后再按需写 Checkpoint：保证 Checkpoint(last_seq_id = K) 严丝合缝对应 State_K！
        if (recorder_.shouldTakeCheckpoint(ev.logical_time_us, state_.hfsm_state.mode_changed)) {
            recorder_.recordCheckpoint(state_);
        }

        // 10. 非阻塞延迟冲刷至有界 TX 队列（由 io_tx_flusher 异步发出，严禁回调重入）
        out_bus_.enqueueBatchNonBlocking(raw_intents_);
    }

    bool restoreFromCheckpoint(const KernelStateSnapshot& snap) noexcept;

private:
    CapabilityProfile profile_;
    KernelState state_;                         // 单一聚合可序列化根状态
    FactIngestor fact_ingestor_;                // 无私有可变状态纯逻辑处理器
    CommandArbitrator arbitrator_;
    TopLevelHFSM hfsm_;
    StatelessBTRunner bt_runner_;
    IntentMerger intent_merger_;
    SafetyShield safety_shield_;
    ActionTracker action_tracker_;
    FaultManager fault_manager_;
    IFlightRecorder& recorder_;
    DeferredOutputBus& out_bus_;
    StaticVector<EffectIntent, 64> raw_intents_;
    StaticVector<VetoReport, 16> veto_reports_;
};

} // namespace cbot::core
```

### 3.2 严格单一写者权威黑板（Single-Writer SSOT）与双轨时间模型

#### 1. 分域强类型切片与编译期唯一写令牌（`WriteToken<SliceT>`）

每个黑板切片在初始化期仅签发**唯一一枚** `WriteToken<SliceT>`，彻底杜绝多人/多模块交叉改写：

| 黑板状态分域（Slice） | 核心字段示例 | **唯一合法写者（Single Writer）** | 典型只读消费者 |
| :--- | :--- | :--- | :--- |
| `HardwareSensorSlice` | 悬崖、碰撞、离地、倾角、雨水、水压、**MCU 硬件安全锁存态** | `FactIngestor (HWA)` | `SafetyShield`、`TopLevelHFSM`、BT 条件节点 |
| `PowerThermalSlice` | 电量 SOC、充放电电流、在桩触点态、电芯温度、是否正在充电 | `FactIngestor (Power)` | `CommandArbitrator`、回充子树、OTA 准入器 |
| `CognitionMapSlice` | 定位质量（Fix/Float/Lost）、当前分区 ID、地图就绪态、算法健康度 | `FactIngestor (Algo/WD)` | 选区校验器、定位退化子树、北向上报器 |
| `StationActuatorSlice` | 清水/污水箱态、尘袋态、机械臂位姿、刀盘转速与升降高度 | `FactIngestor (Actuator)` | 维护/自洁子树、`SafetyShield` |
| `ClockWallSlice` | UTC 秒级时间戳、本地时区偏移、DST 规则、NTP 同步有效标志 | `FactIngestor (WallClock)` | 本地定时预约评估器、勿扰时段（DND）判断器 |
| `TaskLifecycleSlice` | 任务 ID、作业类型、任务主阶段、是否挂起待续作标志 | **`TopLevelHFSM`** | `CommandArbitrator`、OTA 准入器、UI 视图 |
| `TaskProgressSlice` | 已完成分区集、实时断点坐标 `TaskCheckpoint`、进度百分比 | **`StatelessBTRunner`** | 断点持久化器、续作恢复节点、App 进度同步 |
| `FaultSafetySlice` | 当前活跃故障码集、最高等级、自愈重试次数、**安全护栏否决审计计数** | `FaultManager` | `TopLevelHFSM`、声光告警、售后诊断打包器 |

* **同源增量同步（`DirtyMask`）**：任何切片字段发生实际变化即置位对应比特；单步提交时仅读取同一份权威脏切片生成 `StateDigestIntent`，向 App/云端影子/机身灯效与语音同源广播，从机制上根除端云状态脑裂。

#### 2. 单调逻辑时钟 + 墙上时钟双轨建模

* **单调逻辑时钟（`logical_time_us`）**：永远严格递增，由 `DeterministicTimerWheel` 独占驱动所有超时、重试间隔、避雨倒计时、Deadman 保护与仿真快进；
* **墙上时钟（`ClockWallSlice`）**：由系统层 RTC/NTP 通过 `WallClockSync` 事实显式注入，仅用于判断“星期几几点触发预约”及“是否处于勿扰时段”。针对断网开机后连网导致的 **NTP 时钟跳变**与**夏令时切换**：
  * 持久化每个预约项的 `last_fired_slot`（如 `2026-12-02#09:00`），时钟回拨绝不重复触发；
  * 时钟前跳超过宽限窗口（如 15 分钟）时按策略跳过过期预约并上报跳过原因，绝不在半夜补跑白天错过的任务。

### 3.3 六级指令仲裁矩阵、跨品类泛化 HFSM 与轻量无状态 BT

#### 1. 六级指令优先级统一仲裁矩阵

任何内外触发源均不得绕过仲裁器直接切换状态，统一经 `CommandArbitrator` 裁决（北向指令携带 `cmd_id` 实现幂等去重与明确原因码回执）：

| 优先级 | 触发源分类 | 典型事件举例 | 仲裁裁决规则（Preempt / Queue / Reject）与特殊边界 |
| :---: | :--- | :--- | :--- |
| **P0（最高）** | 物理人身安全红线 | MCU 硬件急停锁存、离地/侧翻、水下舱内漏水（按品类策略界定） | 常规运行态**无条件单拍抢占**进入 `EmergencyStop`；**例外边界**：① `Upgrading` 期间执行器本已断电锁死，若正处 MCU/分区原子刷写窗口，由 `SafetyShield` 维持禁能但不强杀刷写（防变砖），刷写结束后再收敛；② `FactoryTest` 使用独立产测安全策略，允许合规测试离地/悬崖开关 |
| **P1** | 致命硬件与进程故障 | 轮毂/刀盘过流堵转、激光雷达停转、算法子进程 Crash 断连 | **立即抢占**作业，冻结运动并落盘任务断点，先进入短暂自愈/悬停，自愈超限升格为 `Fault` |
| **P2** | 本地物理直控与防呆锁 | 实体电源/启停/回充键、长按关机、童锁开关 | 未开童锁时**抢占**远程交互与自动作业；童锁激活时 **Reject** 并触发提示音；长按关机转入 `ShuttingDown` |
| **P3** | 生存边界自主保护 | 低电回充红线（如 <15%）、割草突遇大雨、基站污水箱满、极低电保护关机（<3%） | 低电/大雨/脏布时**抢占挂起**作业并保存 `TaskCheckpoint`，切入 `Returning → TaskSuspended`；极低电直接切 `ShuttingDown` |
| **P4** | 远程主动人机交互 | App 选区清扫/暂停/召回、离线语音、Matter 调度、蓝牙遥控示教（`Teleop`） | 在 `Standby/Working/Paused/TaskSuspended` 合法流转；在 `Upgrading/Fault/EmergencyStop/FactoryTest` 明确 **Reject（附精确原因码）** |
| **P5（最低）** | 后台自治与定时排程 | 本地定时预约到点、充满电自动断点续作、静默 OTA 请求 | **仅在 `Standby` 且无挂起未完任务**（自动续作除外）、非勿扰时段、电量达标时准入；冲突时自动 **Queue 延后**或按规则放弃并上报原因 |

#### 2. 跨品类泛化顶层 HFSM 模态流转

在原 12 模态基础上修复了“扫地机中心化”、“中途回充续扫借道 `Docked` 被误抢占”、“缺少优雅关机态”及“故障复位只能回 `Idle`”四大缺陷，收敛为 **13 个跨品类通用互斥模态**：

```mermaid
stateDiagram-v2
    [*] --> Booting
    Booting --> Standby : 自检通过或 Fail-Open 降级 (区分在桩/离桩/待捞起)
    Booting --> FactoryTest : 检测到产测治具握手密钥

    state OperationalSuperState {
        Standby --> Working : 启动清扫 / 割草 / 洗池 / 建图
        Standby --> Teleop : 蓝牙遥控示教 (割草建边界等，刀盘锁死+Deadman)
        Standby --> Maintenance : 触发基站自洁 / 集尘 / 排污维护
        Standby --> Standby : 静置超时切换低功耗休眠 / 按键唤醒 (支持在桩与离桩)

        Teleop --> Standby : 退出遥控或 Deadman 超时停机
        Maintenance --> Standby : 维护完成或中止

        Working --> Paused : 用户暂停 / 短时中断
        Paused --> Working : 恢复作业
        Paused --> Standby : 超时或用户取消任务
        Paused --> Returning : 召回返航

        Working --> Returning : 任务完结 / P3低电或避雨 / 中途回洗请求
        Returning --> Standby : 任务已完结并成功归位 (在桩/靠壁待捞起)
        Returning --> TaskSuspended : 中途回充或回洗归位 (锁定任务上下文，防 OTA/P5 劫持)

        TaskSuspended --> Maintenance : 执行中途洗布 / 集尘
        Maintenance --> TaskSuspended : 中途维护结束，继续等待充电或条件就绪
        TaskSuspended --> Working : 电量达标 / 雨停延时结束 -> 自动断点续作
        TaskSuspended --> Standby : 用户主动取消续作或超时放弃
    }

    Standby --> Upgrading : OTA 准入通过 (仅限纯空闲在桩 + 电量达标 + 无挂起任务)
    Upgrading --> Booting : 升级完成重启或回滚恢复

    OperationalSuperState --> EmergencyStop : P0 物理安全抢占 (按品类策略判定)
    EmergencyStop --> Standby : 危险解除 + 人工复位并清除 MCU 安全锁存 (按物理态归位)

    OperationalSuperState --> Fault : P1 致命故障或自愈超限
    Fault --> Standby : 自愈或排障清除 (按物理态回在桩/离桩)
    Fault --> Paused : 作业中可恢复轻故障清除且保留断点

    OperationalSuperState --> ShuttingDown : 长按关机 / 极低电保护 (<3%)
    Fault --> ShuttingDown : 极低电保护关机
    ShuttingDown --> [*] : 原子落盘断点与 WAL -> 通知 MCU 断电
```

#### 3. 轻量无状态可序列化 BT 引擎与 `CapabilityProfile` 驱动

为避免原版 `BehaviorTree.CPP` 在**运行态 Checkpoint 完整序列化、禁止物理时钟、零堆分配与 `noexcept`** 四项硬指标上的冲突，中台采用**轻量级无状态可序列化 BT 内核（`StatelessBTRunner`）**：

* **节点完全无状态**：所有控制节点（`Sequence`/`Fallback`/`ReactiveSequence`/`ReactiveFallback`/`Retry`/`Timeout`）与叶子节点本身只保存静态拓扑配置，**严禁持有任何可变成员变量**；所有运行期游标、重试计数、逻辑截止时刻 `deadline_us` 与关联的 `action_id` 全部集中存放在 `KernelState::bt_runtime_state` 定长 POD 表中，随时可微秒级完整序列化与比特级还原。
* **纯逻辑时钟驱动**：`Timeout` / `Delay` 节点全部通过 `state.logical_now` 与 `DeterministicTimerWheel` 计算到期，零 `steady_clock` 调用。
* **生态兼容**：保留声明式配置文件装配（按 `CapabilityProfile` 动态绑定子树）与外置状态投影桥接（可在调试/回放模式下通过独立旁路端口将树节点状态流实时推送至 `Groot2` / `Foxglove` 可视化面板）。

```yaml
# profiles/mower_rtk_dual_blade.yaml 跨品类配置示例
sku_id: "cbot_mower_m8_rtk"
category: "MOWER"
capabilities:
  has_dual_blade_deck: true
  has_rtk_gnss: true
  has_rain_sensor: true
  supports_teleop_mapping: true
safety_policy:
  lift_action: "P0_EMERGENCY_STOP"        # 割草/扫地为 P0 急停；泳池机则配置为 "NORMAL_RETRIEVAL"
  max_tilt_deg: 30.0
  teleop_deadman_timeout_ms: 500
  min_ota_battery_pct: 35
behavior_trees:
  working_main: "trees/mower/rtk_multi_zone_mow.xml"
  returning_dock: "trees/common/smart_dock_retry.xml"
  suspended_wait: "trees/mower/charge_and_rain_wait.xml"
```

### 3.4 正交 `SafetyShield`、MCU↔中台 安全锁存握手与 `ActionTracker` 闭环

1. **MCU 硬件急停 ↔ 中台软件锁存同步契约**：
   * 当发生离地、倾翻、急停拍下或悬崖险情时，**MCU 固件/硬件回路在 `< 5ms` 内自主切断驱动轮与刀盘/滚刷 PWM 并置位 `hw_safety_latched = true`**，随后经 HWA 快通道上报；
   * 中台 `SafetyShield` 检测到 `hw_safety_latched == true` 后，无条件剥离本拍一切运动与执行器开启意图，并将状态收敛至 `EmergencyStop`；
   * 只有当危险传感器全部恢复正常**且收到人工确认复位指令**后，中台才通过 `IHwaChassisPort` 下发带递增令牌的 `ClearSafetyLatch(latch_token)` 请求 MCU 解除硬件锁存，避免中台周期指令意外重启执行机构。
2. **单拍意图合并与 `ActionTracker` 防串味栅栏**：
   * `IntentMerger` 在每拍进入 `SafetyShield` 之前，对发往同一目标端口的冲突意图按优先级合并（如 `STOP > PAUSE > MOVE`）；
   * `ActionTracker` 为每个南向长耗时异步动作分配全局递增 `action_id` 与当前模态代际号 `epoch`，维护 `PendingAck → Accepted → Running → Terminal(Succeeded / Failed / Canceled / TimedOut / VetoedBySafety)` 状态机：
     * 任何 `action_id` 或 `epoch` 过期的迟到南向回调一律静默丢弃（防状态污染）；
     * 针对 MCU 串口或基站弱链路指令，支持有限次自动重发与超时收敛；
     * 一旦某动作被 `SafetyShield` 否决，同拍内立即置为 `VetoedBySafety`，确保 BT 立即感知并走安全退出分支，绝不空等超时。

---

## 四、 HWA（硬件抽象层）轻量架构规范与基础接口参考设计

> **白话版**：HWA 就是跑在 SoC 上的“硬件翻译官”——把不同机型 MCU 五花八门的串口/USB 方言翻译成统一的普通话接口，这样中台和算法不用每换一台硬件就重写一遍。

> [!NOTE]
> **范围说明**：本仓库核心实现聚焦于端侧业务中台，本章对同属 SoC 软件块的 **HWA 层** 给出**精炼的架构规范、核心职能边界与基础接口参考设计**，指导 HWA 与中台、算法及 MCU 的协同解耦，不展开底层串口驱动与芯片寄存器细节。

### 4.1 HWA 定位与四大核心职能

**HWA（Hardware Abstraction Layer）** 是运行在 SoC 上、紧贴通用驱动层与外部 MCU（UART/USB）之上的独立软件服务层。其核心价值在于：**将不同机型千差万别的 MCU 协议帧格式、传感器型号与板级硬件接口屏蔽在 HWA 内部，向上输出一套跨品类、跨机型稳定的标准化硬件抽象契约，实现中台与算法的硬件无关复用**。

HWA 严格收敛于以下 **四大核心职能**（严禁混入业务逻辑、状态机编排或云端策略）：

1. **异构 MCU 数据帧解耦与协议归一**：对接不同机型/不同代际 MCU 的 UART 串口或 USB 私有二进制帧（帧头、字节序、位域差异、版本演进），统一翻译为强类型、语义稳定的标准结构化事件与控制指令。
2. **板级外设与传感能力统一暴露**：收敛与抽象电池 BMS、物理按键、急停/悬崖/碰撞/离地/倾角/雨淋/水位等安规环境传感、机身灯效/蜂鸣、产测硬件触发信号及部分板级电源开关。
3. **双通路数据分发（控制面与高频数据面分离）**：
   * 离散低频控制与状态（数十 Hz 级）经标准控制通道对接**业务中台**；
   * 高频连续原始传感流（如 100Hz～400Hz IMU、高精度轮速里程计）经低延迟/共享内存通道直供**算法块**，绝不绕行中台。
4. **物理通信链路守护与硬件安全透传**：负责串口/USB 帧 CRC 校验、粘包拆包、心跳保活、断链重连、开机 MCU 固件版本/RTC 同步握手，以及高优透传 MCU 硬件急停锁存状态与中台安全解锁令牌。

### 4.2 边界厘清：HWA 层 vs 中台内部南向 Port 适配器

为避免架构概念重叠，必须清晰区分以下两层“抽象”的正交职责：

```mermaid
flowchart LR
    Core["中台纯逻辑内核\n(libcbot_core)"]
    Port["中台南向纯虚 Port\n(IHwaChassisPort 等)"]

    subgraph Adapters["中台 adapters/ (按运行环境装配，解决可测性与同构)"]
        A_Real["real_hwa_ipc\n(真机环境适配)"]
        A_Sim["sim_fast2d / sim_3d\n(虚拟物理场仿真桩)"]
        A_Rep["replay\n(历史黑匣子断言桩)"]
    end

    subgraph RealHW["真机硬件侧 (解决跨机型硬件差异复用)"]
        HWA["HWA 硬件抽象层\n(屏蔽机型 A/B/C 的 MCU 帧与外设差异)"]
        MCU_A["机型 A MCU (UART 协议 v1)"]
        MCU_B["机型 B MCU (USB 协议 v2)"]
        Periph["板级外设 (IMU / 4G / 开关)"]
    end

    Core --> Port
    Port --> A_Real & A_Sim & A_Rep
    A_Real <-->|"标准 HWA IPC 契约"| HWA
    HWA <--> MCU_A & MCU_B & Periph
```

| 对比维度 | HWA 硬件抽象层（SoC 独立硬件服务） | 中台内部南向 Port 适配器（`adapters/`） |
| :--- | :--- | :--- |
| **解决的核心问题** | **跨真机机型复用**：屏蔽不同 SKU、不同硬件平台、不同 MCU 协议帧与驱动接口的物理差异 | **跨运行环境同构**：让同一份中台核心代码在真机、L1 回放、L2 2D 仿真、L3 3D 仿真间零修改切换 |
| **运行位置** | 仅运行在**真机 SoC** 上（独立进程） | 随中台编译装配（真机态对接 HWA，仿真态对接仿真器） |
| **依赖关系** | 依赖 SoC 通用驱动层（UART/USB/GPIO/I2C 等） | 纯面向 `hwa_spec/` 标准契约与内存接口，零物理驱动依赖 |

### 4.3 HWA 基础接口参考设计（轻量契约）

HWA 对外暴露 **4 组简洁的正交抽象通道**，所有跨进程契约统一沉淀在 `hwa_spec/` 头文件中：

| 抽象通道分组 | 方向 | 核心消息 / 接口语义 | 消费方 / 调用方 |
| :--- | :--- | :--- | :--- |
| **1. 底盘与执行器通道** | 双向 | 下行：运动控制权切换、限速/制动、风机/刀盘/水泵/机械臂抽象功率指令、安全锁存解锁请求；上行：轮速/执行器实态、堵转过流、**MCU 硬件急停锁存态** | 业务中台（运动速度高频下发可由算法按控制权直连） |
| **2. 能源与系统身份通道** | 双向 | 上行：BMS 电量/电压/电流/电芯温度/在桩触点、MCU 版本、RTC 时间、产测治具触发；下行：充放电通断控制、软关机/整机断电指令 | 业务中台 |
| **3. 交互与环境传感通道** | 双向 | 上行：物理按键事件、悬崖/碰撞/离地/倾角/翻盖/雨淋/水位与舱内漏水告警；下行：机身灯效模式、指示灯/蜂鸣控制 | 业务中台 |
| **4. 算法高频旁路通道** | 单向直传 | 100Hz～400Hz 带单调硬件时间戳的 IMU、码盘/轮速里程计（共享内存或低延迟本地通道） | **算法块直连（不经中台）** |

#### 基础 C++ 契约参考（`hwa_spec/` 示意）

```cpp
namespace cbot::hwa {

// 1. 标准化硬件安全锁存与底盘传感事实（屏蔽所有机型原始位域差异）
struct SafetyLatchState {
    bool hw_estop_latched{false};       // MCU 硬件条件反射已锁存停机
    uint32_t latch_reason_mask{0};      // LIFT / TILT / CLIFF / ESTOP_BTN / WATER_INGRESS
    uint32_t latch_epoch{0};            // 锁存代际号，用于与中台 ClearSafetyLatch 令牌匹配
};

struct ChassisTelemetry {
    uint64_t hw_timestamp_us{0};
    SafetyLatchState safety_latch;
    uint32_t bumper_cliff_mask{0};
    float tilt_deg{0.0f};
    bool rain_detected{false};
    bool submerged_in_water{false};     // 泳池机入水/出水传感统一抽象
    uint32_t actuator_fault_mask{0};    // 轮毂/刀盘/风机/水泵过流或堵转
};

// 2. 标准化执行器控制意图（跨扫地/割草/泳池统一枚举与归一化参数）
enum class ActuatorKind : uint8_t {
    kChassisDrive, kVacuumFan, kMowerBladeDeck, kPoolPump, kRoboticArm, kStationModule
};

struct ActuatorCommand {
    uint64_t action_id{0};              // 与中台 ActionTracker 对齐的关联 ID
    ActuatorKind kind{ActuatorKind::kChassisDrive};
    bool enable{false};
    float normalized_level{0.0f};       // 归一化档位 [0.0, 1.0]，由 HWA 映射至具体硬件转速/PWM
};

// 3. 标准化 BMS 电源与系统信息
struct BatteryBmsState {
    uint8_t soc_pct{0};
    int16_t current_ma{0};
    int16_t temp_deci_c{0};             // 0.1℃ 单位
    bool on_dock_contact{false};
    bool is_charging{false};
};

// 4. HWA 面向中台的轻量抽象服务接口（真机由 HWA IPC 客户端实现，仿真由虚拟世界桩实现）
class IHwaServicePort {
public:
    virtual ~IHwaServicePort() = default;
    virtual bool isHwaReady() const noexcept = 0;
    virtual bool sendEmergencyStop() noexcept = 0;                          // 走高优不丢弃槽位
    virtual bool sendClearSafetyLatch(uint32_t latch_epoch) noexcept = 0;   // 中台解锁 MCU 硬件锁存握手
    virtual bool sendActuatorCommand(const ActuatorCommand& cmd) noexcept = 0;
    virtual bool sendPowerOffRequest(uint32_t delay_ms) noexcept = 0;       // 优雅关机断电通知
    virtual bool sendIndicatorCommand(uint16_t led_pattern, uint16_t beep_code) noexcept = 0;
};

} // namespace cbot::hwa
```

---

## 五、 端侧中台重点职能的核心业务与交互流程

> **白话版**：光看模块切分还不够直观，这一章用 5 张时序/流程图演示真实干活时各部分怎么配合：开机怎么握手、低电回充怎么防打断续扫、急停怎么在 20ms 内拦住、多路指令怎么同步以及离线预约和 OTA 怎么配合。

为直观展示上述静态分层与内核契约如何在真实量产场景下动态运转，本节梳理端侧中台最核心的 **五大典型业务流程**。

### 5.1 流程一：整机冷启动、HWA/MCU 握手与 Fail-Open 降级就绪流程

保证冷启动时底层硬件与算法有序就绪；同时遵循 **Fail-Open 防变砖原则**——即便某个外设或算法节点在超时窗口（如 30s）内崩溃未就绪，中台仍安全降级进入 `Standby` 并上报诊断码，确保用户与售后依然可以通过 BLE/IoT 拉取黑匣子日志或执行 OTA 自救。

```mermaid
sequenceDiagram
    participant Base as SoC 系统基座
    participant HWA as HWA 层 (对接 MCU)
    participant Mid as 端侧业务中台 (Booting)
    participant Algo as 算法块 (SLAM / Nav)

    Base->>HWA: 启动 HWA 服务并打开 UART/USB 物理链路
    Base->>Mid: 启动 cbot_mid_daemon (InitPhase 加载 Profile 与内存池)
    Mid->>Mid: A/B 双槽校验加载配置与持久化断点 + 启动逻辑时间轮
    Mid->>HWA: 查询 HWA 就绪 + 请求 MCU 版本与 RTC 墙上时间
    HWA-->>Mid: 返回 MCU 版本 + RTC WallClockSync + 初始物理传感 (在桩/离桩)
    Mid->>Algo: 订阅算法健康心跳并等待就绪确认 (设定 30s 逻辑超时)

    alt 正常路径：HWA 与核心算法均在超时内就绪
        Algo-->>Mid: 上报 AlgoReady 摘要
        Mid->>Mid: 核验上次 OTA 升级结果标志 (若有) -> 上报 OTA 事件
        Mid->>Mid: HFSM 跃迁 Booting -> Standby (依据物理态置位在桩/离桩)
    else 降级路径 (Fail-Open)：部分算法或传感器 30s 超时未就绪
        Mid->>Mid: 写入对应启动故障码至 FaultSafetySlice
        Mid->>Mid: HFSM 仍放行 Booting -> Standby (禁止启动作业，但开放 BLE/IoT 诊断与 OTA)
    end
```

### 5.2 流程二：作业全生命周期与中途回充/回洗断点续作流程

展示 `CommandArbitrator`、`TopLevelHFSM`、`StatelessBTRunner`、`TaskSuspended` 保护态与 `ABSlotAtomicWriter` 如何协同完成“作业 → 低电/脏布挂起 → 回充维护（防误劫持） → 无损续作 → 结算”全闭环：

```mermaid
sequenceDiagram
    participant User as App / 按键 / 语音
    participant Mid as 中台大脑 (brain_strand)
    participant Algo as 算法块 (Nav / SLAM)
    participant HWA as HWA / 基站执行器
    participant Flash as 原子落盘 (io_persist_bg)

    User->>Mid: 下发作业指令 (cmd_id=101, 选区清扫/割草)
    Mid->>Mid: Arbitrator 准入与前置校验 (电量/地图/无安规故障/非 OTA) -> 返回 Accepted
    Mid->>Mid: HFSM: Standby -> Working，装配 SKU 行为树并启动 Tick
    Mid->>HWA: 启动执行机构 (风机/刀盘/水泵)
    Mid->>Algo: 下发区域作业目标 (action_id=42, epoch=3)

    loop 活跃作业期
        Algo-->>Mid: 上报进度摘要与已完成分区 -> 更新 TaskProgressSlice
    end

    HWA-->>Mid: 电量跌破 15% (或割草触发雨淋 / 扫地触发回洗阈值)
    Mid->>Mid: Arbitrator 触发 P3 保护抢占 -> BT 单拍挂起并导出 TaskCheckpoint
    Mid->>Flash: 异步请求 A/B 双槽原子落盘 TaskCheckpoint
    Mid->>Algo: 取消当前作业 (42) 并下发返航归位目标 (action_id=43)
    Mid->>HWA: 收起/停转刀盘与主刷，HFSM: Working -> Returning

    HWA-->>Mid: 对桩触点接通 (on_dock_contact = true)
    Mid->>Mid: HFSM: Returning -> TaskSuspended (锁定未完任务上下文)
    Note over Mid: 期间若收到 OTA 或 P5 定时预约，Arbitrator 检出 TaskSuspended 自动 Reject/Queue，绝不劫持！

    opt 扫地机中途回洗或集尘
        Mid->>HWA: HFSM: TaskSuspended -> Maintenance -> 执行洗布/集尘后回 TaskSuspended
    end

    HWA-->>Mid: 电量充至续作阈值 (如 80%) 或避雨倒计时到期
    Mid->>Mid: HFSM: TaskSuspended -> Working，从 TaskProgressSlice 恢复断点续作
    Algo-->>Mid: 全部区域作业完成
    Mid->>Mid: HFSM: Working -> Returning -> Standby，清除断点并归档本次作业记录
```

### 5.3 流程三：P0 物理安全抢占（MCU 硬件急停 + 中台锁存收敛）与算法崩溃自愈

体现**双纵深安全防线**（MCU 硬件条件反射 `< 5ms` 兜底 + 中台快通道 `< 20ms` 状态收敛与安全解锁）及**算法独立进程崩溃防连坐自愈**：

```mermaid
sequenceDiagram
    participant MCU as 外部 MCU (硬实时域)
    participant HWA as HWA 层
    participant Fast as io_rt_fast (SCHED_FIFO)
    participant Brain as brain_strand (SCHED_FIFO 最高优)
    participant Algo as 算法块 (独立进程)

    rect rgb(255, 240, 240)
        Note over MCU,Brain: 场景 A：物理安全红线触发 (如机身离地 / 倾翻 / 急停拍下)
        MCU->>MCU: < 5ms 硬件条件反射：直接切断电机/刀盘 PWM 并置位 hw_estop_latched=true (epoch=7)
        MCU->>HWA: UART/USB 急报安规与锁存帧
        HWA->>Fast: 经实时快通道发送 ChassisTelemetry (不经 SCHED_OTHER 慢通道)
        Fast->>Brain: 高优 SPSC 队列优先出队 (总延迟 < 20ms)
        Brain->>Brain: Arbitrator P0 抢占 -> HFSM: Working -> EmergencyStop
        Brain->>Brain: SafetyShield 裁剪本拍一切运动意图，ActionTracker 置 VetoedBySafety
        Brain->>Algo: 通知取消当前导航规划
        Brain->>HWA: 同步下发停机确认与告警灯效/语音
        Note over MCU,Brain: 后续：传感器恢复正常 + 用户按下复位确认 -> Brain 发送 ClearSafetyLatch(epoch=7) 解锁
    end

    rect rgb(240, 248, 255)
        Note over HWA,Algo: 场景 B：算法子进程异常崩溃 (Segfault / OOM / kill -9)
        Algo--xFast: Watchdog 通过 pidfd / IPC EOF 毫秒级捕获进程退出 (不苦等 200ms 心跳)
        Fast->>Brain: 快通道注入 ProcessHealth(Algo, CRASHED)
        Brain->>Brain: Arbitrator P1 抢占 -> 挂起并保护断点，输出最高优停机意图
        Brain->>HWA: < 20ms 内经 P0/P1 专用 TX 槽位下发底盘安全刹停
        Note over MCU: 双重兜底：即便中台繁忙，MCU 底层 150~300ms 收不到速度帧亦自动刹停
        Brain->>Algo: 触发 Watchdog 分级后台重启并恢复定位上下文 (连续 3 次失败则升格 Fault 报修)
    end
```

### 5.4 流程四：多源并发指令仲裁与权威状态端云同源同步流程

展示北向多入口（App、离线语音、物理按键、本地预约）并发冲击时，中台如何依靠**单线程全序入口 + 仲裁矩阵 + 权威黑板 `DirtyMask`** 杜绝并发乱序与端云脑裂：

```mermaid
flowchart LR
    Src1["App / MQTT 指令\n(慢通道解析, 携带 cmd_id)"] --> Q_Slow["慢通道队列"]
    Src2["实体按键 / 离线语音\n(快通道低延迟)"] --> Q_Fast["快通道队列"]
    Src3["定时预约到期\n(WallClock + TimerWheel)"] --> Seq

    Q_Fast -->|"优先出队"| Seq["brain_strand 入口定序\n分配单调 seq_id + 记 WAL"]
    Q_Slow --> Seq

    Seq --> Arb["CommandArbitrator\n1. 校验 cmd_id 防重复执行\n2. 按 P0~P5 裁决 抢占/排队/拒绝"]
    Arb -->|"若被拒绝"| AckRej["输出 CommandAck(Rejected, ReasonCode)"]
    Arb -->|"若被接纳"| Core["HFSM + BT + SafetyShield 演进"]

    Core --> Commit["唯一权威黑板提交\n更新 DirtyMask 脏分域掩码"]
    Commit --> Digest["生成唯一同源 StateDigestIntent"]
    Digest --> Out1["IoT 云端影子 / App 增量推送"]
    Digest --> Out2["机身灯效 / 语音 / 屏幕同步"]
```

### 5.5 流程五：离线本地定时预约与 OTA 业务准入编排流程

体现 **100% 断网自治** 与 **系统基座（执行刷写）↔ 业务中台（准入裁决与编排）** 的清晰分工：

```mermaid
sequenceDiagram
    participant Sys as SoC 系统基座 (OTA 服务 / RTC)
    participant Mid as 端侧业务中台 (brain_strand)
    participant HWA as HWA 层 (MCU / 基站)

    rect rgb(245, 250, 240)
        Note over Sys,Mid: 场景 A：家庭断网下的本地定时预约与 NTP 跳变防重
        Sys->>Mid: 周期或校时事件注入 WallClockSync(utc_s, tz_offset, valid)
        Mid->>Mid: 1Hz 逻辑节拍驱动 ScheduleEvaluator 比对 ClockWallSlice 与预约表
        Mid->>Mid: 校验 last_fired_slot (防 NTP 回拨重跑) & 宽限窗 (防前跳半夜补跑)
        Mid->>Mid: Arbitrator P5 准入校验 (仅 Standby + 无挂起任务 + 非 DND + 电量达标)
        Mid->>Mid: 校验通过 -> 自动启动离线本地作业并持久化 last_fired_slot
    end

    rect rgb(252, 246, 235)
        Note over Sys,HWA: 场景 B：OTA 升级准入裁决与多固件协同刷写
        Sys->>Sys: 系统基座静默下载固件包并完成签名校验
        Sys->>Mid: 发起 OTA 业务准入请求 (含手动触发或夜间静默窗口)
        Mid->>Mid: Arbitrator 强校验：active_mode==Standby && on_dock && !hasSuspendedTask && soc>=阈值 && 无 P0/P1 故障
        alt 准入拒绝
            Mid-->>Sys: 返回拒绝原因码 (如作业中/电量不足/有未完续扫任务)
        else 准入通过
            Mid->>Mid: HFSM: Standby -> Upgrading，锁定全部运动与执行器意图，写入 OTA 追踪标志
            Mid-->>Sys: 授权开始刷写 (按序编排：基站子固件 -> MCU 固件 -> SoC A/B 分区)
            HWA-->>Mid: 实时回传 MCU 刷写进度 -> 经权威黑板同步至 App 与机身灯效
            Sys-->>Mid: 全部刷写完成请求重启 (或某环节失败执行分区回滚)
            Mid->>Mid: 原子落盘状态后进入重启 -> 下次冷启动由 Booting 核验并上报最终 OTA 结果
        end
    end
```

---

## 六、 Simulation-First 三级仿真与秒级比特级确定性回放

> **白话版**：这一章讲怎么把前面守住的纪律变成超强生产力——如何不改代码就能用假时钟在 5 分钟内跑完 24 小时测试，以及怎么拿回用户的黑匣子文件 3 秒原样复现现场 Bug。

### 6.1 零 `#ifdef SIM` 双轨时钟虚拟化

1. **封杀直接物理时间调用**：`core/` 目录严禁出现 `std::chrono::steady_clock::now()`、`system_clock::now()`、`gettimeofday()` 或 `sleep`。
2. **逻辑定时器虚拟化（`DeterministicTimerWheel`）**：所有延时与周期逻辑全部注册在内核最小堆中：
   * **真机模式**：`RealClockAdapter` 据堆顶到期时间配置 Linux `timerfd`，到期推送 `TimeElapsed`；
   * **超倍速仿真模式**：`FastForwardClockAdapter` 在队列排空后**零物理等待**，直接将虚拟时钟拨快至最近到期时刻 `next_due_us` 并立即弹出事件，使真实世界 **24 小时** 的跨零点预约、充电等待与多轮续扫在数秒至数分钟内跑完。
3. **墙上时钟仿真注入**：L2 仿真器可在指定逻辑时刻主动注入 `WallClockSync`（如模拟跨午夜、夏令时跳变、断网后 NTP 突然校偏 ±2 小时），实现预约与 DND 边界的 100% 确定性覆盖。

### 6.2 三级闭环仿真（SIL）工程装配矩阵

同一份 `libcbot_core.a` 静态库分别装配三组 `adapters/` 构建完整质量防线：

| 仿真层级 | 可执行目标 | 时钟注入 | 外部端口适配器注入 | 核心工程用途与执行频次 |
| :--- | :--- | :--- | :--- | :--- |
| **L1 开环事件回放 (LogSim)** | `cbot_replay_cli` | `ReplayTraceClock` | `AssertionStubPorts`（只断言不外发） | **每次本地排障 / PR 必跑**：毫秒级回灌现场 `.mcap` 与 **Checkpoint 等价性断言** |
| **L2 轻量 2D 超倍速闭环 (Fast SIL)** | `cbot_fast_sil_runner` | `FastForwardClock` (10x～100x) | `Sim2DWorldPorts`（轻量运动学、耗电、水箱、MCU 锁存与故障注入） | **每次 Git 提交 CI 门禁必跑**：5 分钟内跑通等效 24h 数百个复合异常用例 |
| **L3 高保真全栈 3D 闭环 (3D SIL)** | `cbot_mid_daemon` + `sim_3d_bridge` | `SimSyncClock`（同步 `/clock`） | `Gazebo / Isaac Sim Bridge`（对接真实算法块进程） | **每日夜间构建 / 发版前联调**：验证草地打滑、泳池水动力学爬壁与动态避障耦合 |

### 6.3 `Checkpoint + Event WAL` 黑匣子与 3 秒秒级复现

1. **紧凑二进制流结构（兼容 MCAP）**：内存维护 8MB～16MB 固定环形缓冲区，包含三条标准通道：
   * `/cbot/meta`：固件 `git_commit_sha`、`CapabilityProfile` 哈希指纹、初始随机种子与 Schema 版本；
   * `/cbot/checkpoint`：每 **30 秒** 或每次 HFSM 模态跳变后（**在 `commitStep()` 之后写入**）保存一帧完整 `KernelState` 镜像（约 12KB～24KB，涵盖黑板、HFSM、BT 游标表、ActionTracker、TimerWheel 与仲裁队列）；
   * `/cbot/events`：定序后连续 `EventEnvelope` 增量流（单帧 32～128 字节）。
2. **落盘限流与隐私脱敏**：遇到 `Fault` 或用户触发上传时，`io_persist_bg` 将环形缓冲快照压缩（`zstd/lz4`）为 1～3MB `.mcap` 落盘；强制执行**存储配额与频率限流**（如单小时最多落盘 6 次、目录循环配额 ≤ 50MB，防止故障死循环磨爆 Flash），上传云端前自动剥离 `UserCommand` 中的敏感字段（Wi-Fi 凭证、家庭坐标与房间隐私文本）。
3. **3 秒复现与 Checkpoint 等价性 CI 守卫**：
   * 研发执行 `cbot_replay_cli --bag issue_9527.mcap --seek-before-fault 15s --groot-pub`，工具校验版本指纹后定位最近 Checkpoint，**1 秒内还原完整 `KernelState`** 并逐事件重演（可挂载 Linux `rr` 执行 `reverse-continue` 倒带排障）；
   * CI 强制运行 **Checkpoint 等价性测试**：验证“从开机连续跑至时刻 T”与“从时刻 T/2 的 Checkpoint 恢复再回放至 T”每一步输出意图与黑板 CRC **100% 比特级一致**。

---

## 七、 量产级可靠性治理与 CI 六大硬性验收红线

> **白话版**：架构设计不能只停留在文档口头上，这一章定下量产不能掉电变砖、不能内存泄漏的底线做法，并把关键指标写进每次代码提交都要过关的 CI 自动门禁。

### 7.1 内存有界、Flash 磨损保护与 A/B 双槽掉电原子落盘

1. **两阶段生命周期与零分配守卫**：严格区分 `InitPhase`（完成配置解析、BT 静态拓扑装载与全部对象池/环形队列预分配）与 `RunPhase`（`brain_strand` 禁止裸 `new/malloc`、禁止动态启停线程与打开 FD）；单测阶段通过自定义全局 `operator new` 钩子自动守卫 `stepOneEvent` 零堆分配。
2. **Flash 寿命管控**：高频进度与遥测仅驻留内存或 `/dev/shm`；仅在用户改配、任务挂起落盘断点、任务完结结算或关机前写入持久化介质。
3. **A/B 双槽 Ping-Pong 掉电原子持久化协议（`ABSlotAtomicWriter`）**：
   彻底规避传统硬链接/多步 `rename` 的目录元数据掉电窗口，核心配置、定时排程、地图索引与 `TaskCheckpoint` 强制采用双槽文件（`<name>.slot0` 与 `<name>.slot1`）：
   ```text
   文件布局：[Magic | SchemaVer | GenSeq (单调递增 uint64) | PayloadLen | Payload | CRC32]
   写入流程：
     Step 1: 永远只写入较旧的那个槽位（绝不触碰当前已验证有效的最新槽位！）
     Step 2: 写满后调用 fsync(fd_target_slot) 并关闭，确保数据与文件元数据落盘
     Step 3: 若为首次创建槽位文件，对父目录执行 fsync(fd_dir)
   读取与兼容流程：
     开机同时校验 slot0 与 slot1 的 Magic 与 CRC32，择优选取有效且 GenSeq 更大者；
     若 SchemaVer 低于当前固件，执行向前兼容迁移器；若 OTA 回滚降级遇到高版本字段，按保留未知字段/安全默认策略无损降级。
   ```

### 7.2 断网自治、双向看门狗与工厂产测治理

* **100% 断网离线自治**：外网中断时本地按键、离线语音、本地定时预约（`ClockWallSlice` 驱动）、完整清扫/割草/洗池、回充与维护自洁全部闭环运行，连网后按脏版本号与离线记录增量补传。
* **双向多级看门狗体系**：
  * **中台监控下游**：对算法块与 HWA 采用 **`pidfd`/IPC EOF 瞬时崩溃感知（< 5ms 触发，< 20ms 完成刹停）** + **200ms 周期心跳监测（兜底进程死锁僵死）**，结合分级重启自愈（连续失败 3 次升格 `Fault`）；
  * **底层与系统监控中台**：外部 MCU 侧内置 **150～300ms 速度指令失联看门狗**（中台或导航僵死时底盘自主刹停）；SoC 侧启用硬件看门狗 `/dev/watchdog` 与系统 `init/systemd` 守护 `cbot_mid_daemon` 异常自拉起。
* **原生内置工厂产测模态（`FactoryTest`）**：仅启动期握手机械治具密钥后进入，旁路常规任务树与消费级 P0 跳转，支持单点执行器驱动、悬崖/离地/超声逐颗标定与气密/深度计校验，量产固件与产测代码 100% 同源。

### 7.3 架构落地六大硬性验收标准（CI 自动化门禁）

以下六条指标直接转化为仓库 CI 静态扫描与自动化压测门禁，任一不达标禁止合入主干：

| 验收维度 | 硬性可量化工程验收指标 |
| :--- | :--- |
| **1. 纯净边界与零堆分配** | 静态扫描 `core/` 目录：包含 `sys/socket.h`、`termios.h`、硬件厂商 SDK 头文件、`#ifdef SIM` 宏及直接物理时钟/`sleep` 调用的代码行数为 **0**；`stepOneEvent` 运行期 `operator new` 触发次数为 **0**。 |
| **2. 零穿透 SKU 扩展** | 新增一款衍生机型（如裁剪机械臂或切换单/双刀盘），仅允许增改 `profiles/` 配置与 HWA 侧机型映射，`core/` 与 `runtime/` 代码改动行数为 **0**。 |
| **3. 毫秒级安全抢占与防阻塞** | 在 CPU 80% 满载、慢通道持续涌入大体积 JSON 及弱网重连背景下，P0 硬件事件经快通道至 `IHwaServicePort` 发出停机确认的 P99 端到端延迟 **< 20ms**；同步回调重入次数为 **0**。 |
| **4. 超倍速 SIL 效率** | 在标准 4 核 CI 容器中，通过 L2 超倍速闭环仿真在 **5 分钟内** 100% 通过等效真实世界 **24 小时** 的复合异常回归集（含断网、跨零点、NTP 跳变、低电续扫与离地抢占）。 |
| **5. 秒级比特级回放与等价性** | 任意 `.mcap` 现场黑匣子包在 PC 端从最近 Checkpoint 恢复耗时 **< 3 秒**；CI **Checkpoint 等价性测试** 100% 通过（任意切点恢复回放与连续运行终态及意图序列 **100% 比特级一致**）。 |
| **6. 长稳与断电混沌容错** | 7×24h 压测 RSS 内存零持续爬升、FD 句柄零泄漏；执行随机 `kill -9` 强杀算法子进程与随机掉电模拟 **500 次**，中台均安全刹停或自愈，A/B 双槽持久化文件损坏率为 **0**。 |
