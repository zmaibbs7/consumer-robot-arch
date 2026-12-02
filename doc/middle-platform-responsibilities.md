# 割草机业务中台（`biz2`）职能具体清单

> **编写依据**：本文档综合 `biz2` 仓库的架构文档（[design.md](file:///Users/zmf/Project/codes/Mova/dreame/biz2/design.md)、[01_startup_and_tick.md](file:///Users/zmf/Project/codes/Mova/dreame/biz2/docs/01_startup_and_tick.md)、[02_control_and_task_flow.md](file:///Users/zmf/Project/codes/Mova/dreame/biz2/docs/02_control_and_task_flow.md)、[03_architecture_evaluation.md](file:///Users/zmf/Project/codes/Mova/dreame/biz2/docs/03_architecture_evaluation.md)）与全仓核心头文件、模块交互接口（`core/` 11 个子域 + `modules/` 28 个业务模块 + 41 个状态机节点 + 133 个原子任务 + 76 项 GET/SET 协议 + 16 条算法异步 RPC 通道），系统梳理出割草机中台的全部具体职能。

---

## 一、中台定位与职能全景总览

`biz2` 是运行在割草机器人主控芯片上的**单进程核心业务中台**（ROS 1 `roscpp` + C++17，20Hz / 50ms 单主线确定性 Tick 驱动 + 异步 I/O 线程池）：

- **承上（人机与云管端）**：统一接入 BLE 蓝牙、IoT 云平台、机身屏幕/物理按键三路输入，负责协议归一、优先级缓冲、状态同步、属性事件上报及文件上下行。
- **居中（状态与业务编排）**：通过“四层分层状态机（HSM）+ 7 大流程处理器（Process/Delegate）+ 133 个原子任务流水线（TaskPipeline）”管理全生命周期任务、抢断与异常恢复。
- **启下（算法与硬件控制）**：向下通过双 Topic 异步 `RPCManager` 调度 SLAM、Navigation、AI 视觉、SGM 双目、RTK 等算法节点，并通过 HWA 硬件抽象层管控 MCU 底盘、刀盘、电池、雷达、相机、灯效、语音等外设。

```mermaid
flowchart TB
    subgraph Up["上行交互端"]
        App["App / IoT 云平台"]
        BLE["近场 BLE 蓝牙"]
        HMI["机身屏幕 / 按键 / 翻盖"]
    end

    subgraph Mid["biz2 割草机中台 — 十二大职能域"]
        direction TB
        D1["1. 割草作业 / 地图自学习 / 安防巡航"]
        D2["2. 地图建图 / 编辑 / 备份 / 信号热力图"]
        D3["3. 自动回充 / 多策略出桩 / 充电策略"]
        D4["4. 预约计划表 / 雨淋保护 / 天气与日照"]
        D5["5. RTK 差分定位 / GNSS 防盗电子围栏"]
        D6["6. MCU 底盘 / 刀盘 / 电池 / 电源 / 机械臂"]
        D7["7. 感知外设 (雷达/相机) / AI 避障与安防"]
        D8["8. 中断故障中枢 / 安全防盗 / 系统健康监控"]
        D9["9. 本地交互 (屏幕页面栈 / 语音 / 灯效)"]
        D10["10. 多通道通信 / Wi-Fi+4G 融合 / 配网"]
        D11["11. 云端上传下载 / OTA 升级 / 埋点日志"]
        D12["12. 冷启动 / 时间同步 / 标定 / 产测 / 录包"]
    end

    subgraph Down["下行执行端"]
        Algo["算法节点群 (SLAM / Nav / AI / SGM / RTK)"]
        HWA["HWA / MCU / 传感器 / OS 网络与音频"]
    end

    Up <--> Mid
    Mid <--> Down
```

### 十二大职能域速查矩阵

| 编号 | 职能域 | 核心承担模块 / 底座 | 主要内部状态机 / 交互入口 |
| :---: | :--- | :--- | :--- |
| **01** | **割草作业、自学习与安防巡航** | `WorkingProcess`（4 Delegate）、`StateWorking`、`StateLearning`、`Task`、`Record` | `STATE_WORK`（8 子态）、`STATE_LEARNING`（8 子态）、`MISSION`/`EDGE`/`REGION`/`AREA`/`CRUISE_*` |
| **02** | **地图全生命周期与空间数据** | `MapManager`、`Map`、`SignalMapManager`、`MappingProcess`、`StateMapping` | `STATE_MAPPING`（15 子态）、`MAPL`/`MAPI`/`MAPD`/`REGD`/`TRAP`、`NAV_MAP_ORDER` |
| **03** | **回充、出桩与充电策略** | `DockingProcess`、`WorkingStateDock`、`MappingStateDock`、`Mcu`、`Monitor` | `START_DOCK_*`/`REDOCK_*`/`STOP_DOCK`、`DOCK_ORDER`、`BASE_CONNECTED` |
| **04** | **预约调度、雨淋与天气日照联动** | `Schedule`、`RainDetection`、`Weather`（`SunCalculator`） | `SCHDI`/`SCHDS`/`SCHDC`/`SCHDD`/`SCHDR`、`WRP`/`RPET`/`WRF`/`WFS`/`WINFO`/`FDP` |
| **05** | **RTK 差分定位与 GNSS 防盗围栏** | `Rtk`、`StateRtkScan`、`LteController`、`GnssAnchor`、`GnssUploader` | `STATE_RTK_SCAN`、`RTK_*` 指令、`/rtk_state`、`/hwa/gnss_location`、`/rtk_location` |
| **06** | **MCU 底盘、刀盘、电池与电源控制** | `HardwareManager`、`Mcu`（`MotionDelegate`）、`ArmDelegate` | `/hwa/main`、`/hwa/request`、`/hwa/system`、`/biz/status`、`REMOTE`/`ARM` |
| **07** | **感知外设与 AI 视觉安防** | `Lidar`、`Camera`、`Monitor`、`Utilities`、`Task` | `LIDAR_MODE_ORDER`、`AI_*_ORDER`、`SGM_ORDER`、`WATCH_VEDIO`/`REC`/`AOP` |
| **08** | **中断故障中枢、安全防盗与健康监控** | `Interrupt`、`Monitor`、`PreCheckDelegate`、`ConfigManager` | `INTERRUPT_*`（150+ 项）、`CLEAR_FAULT`/`LOCK_DEVICE`/`PIN`/`ATA`/`DND`/`CMS` |
| **09** | **本地人机交互（屏幕/语音/灯效）** | `Screen`（30+ Pages）、`Voice`、`Led` | `UI_*` 串口协议、`ogg123` 播报线程、`StripLightCtrl`/`PannelLightCtrl` |
| **10** | **多通道通信、网络管理与配网** | `DataManager`、`BtChannel`、`IotChannel`、`Network`、`Wlan`/`LteController`、`StatePairNet` | `STATE_PAIR_NET`、`NET`/`PAIR_NET`、`/ble/*`、UDP `50000<->40000`、`/wpa_*` |
| **11** | **云端文件上下行、OTA 与埋点日志** | `Upload`（6+ Uploader）、`Download`、`HttpClient`/`IotClient`、`Track`、`Monitor` | `UPLOAD_FILE`/`DOWNLOAD_FILE`/`OTA`、`/biz/track`、`task_fail.log` |
| **12** | **冷启动、时间同步、标定、产测与杂项** | `Initializer`、`InitProcess`、`TimeManager`、`Diagnostic`、`RosBagProcess`、`StateRemote`/`Factory`/`Display` | `STATE_INIT`/`REMOTE`/`FACTORY_TEST`/`DISPLAY`、`TIME`/`DLS`/`CHECK`/`ROSBAG`/`DBG` |

---

## 二、十二大职能域详细清单

### 职能域 1：割草作业、地图自学习与安防巡航编排

核心源码：[working_process.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/process/working/common/working_process.h)、[start_delegate.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/process/working/common/delegate/start_delegate.h)、[running_delegate.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/process/working/common/delegate/running_delegate.h)、[pause_delegate.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/process/working/common/delegate/pause_delegate.h)、[action_types.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/data/action_types.h#L34-L48)、[record.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/data/record.h)

| 职能子类 | 具体职能项 | 触发方式 / 协议指令 | 关键执行机制与模块交互 |
| :--- | :--- | :--- | :--- |
| **核心割草任务** | **全局割草** | `MISSION (100)` / 屏幕 / 计划表 | 从 `MapManager` 拉取全图区域 ID，拼装区域偏好与防伤草参数，经 `TASK_NAV_MISSION` 下发导航执行全图割草 |
| | **沿边割草** | `EDGE_MISSION (101)` | 获取全图或指定区域边界列表 `Edge{region, edge}`，走 `WORK_EDGE_MISSION_PRE` -> `TASK_NAV_EDGE_MISSION` |
| | **区域割草** | `REGION_MISSION (102)` | 按 App 指定的多个 `regionId` 列表下发导航并接收导航重排后的执行顺序与预估时长 |
| | **局部/划区割草** | `AREA_MISSION (103)` | 针对用户临时划定的局部区域 `areaId` 下发定点作业 |
| | **计划表/障碍物补割** | `PLAN_MISSION (104)` / `OBSTACLE_MISSION (105)` | 承载预约任务及避障遗漏区域的补充割草指令枚举 |
| | **保养/清洁点前往** | `MAINTENANCE_MISSION (109)` | 调度机器自主导航前往用户设定的清洁/保养点位，到达后触发 `INTERRUPT_MSG_CLEAN_POINT_ARRIVEED` |
| **断点续割体系** | **暂停手动/自动续割** | `RESUME (5)` / 内部 `INTERRUPT_MSG_BREAKCONTINUE` | `StartDelegate::processResume` 从 `ROBOT_RECORD` 还原原指令类型、区域/沿边/巡航点及续割 ID，按位姿走 `RESUME_WORK_*` 流水线 |
| | **跨任务断点持久化** | `CACHED_MISSION (508)` / `RegionState` | 运行期每收到 `/nav/state` 即落盘 `clean_state*.json`；支持按区域保存未完成进度、断点保留天数 `resumeKeep` 与历史轨迹恢复 |
| **地图自学习** | **地图自学习任务** | `LEARNING_MISSION (110)` / `FINISH_MAP_LEARN (519)` | 独立进入 `STATE_LEARNING`（8 子态），驱动 `START_LEARN_IN/OUT_BASE` -> `TASK_NAV_LEARNING_MAPPING` -> `TASK_SLAM_SAVE_MAP_LEARNING` -> `TASK_MAP_LEARNING_FINISHED`，学习未学习区域并上报 `PROPERTY_MAP_LEARNING_RESULT` |
| **庭院安防巡航** | **定点巡航 / 沿边巡航** | `CRUISE_POINT_MISSION (107)` / `CRUISE_EDGE_MISSION (108)` | 通过 `CRUISE_POINT` / `CRUISE_EDGE` 流水线开启 `TASK_AI_CAPTURE_WORK` 与巡航导航，按配置圈数巡逻 |
| | **巡航点/边可达性查询** | `CRUISE_POINT_QUERY (111)` / `CRUISE_EDGE_QUERY (112)` | 在待机或作业态通过 `TASK_NAV_CRUISE_POINT/EDGE_QUERY` 校验巡航路线可行性 |
| | **巡航自动拍照与队列调度** | `StartDelegate::initCaptureQueue` / `RunningDelegate::onCruiseAiPhoto` | 按区域面积与巡航圈数预计算拍照进度时机队列，订阅 `/nav/cruise_state` 触发定时抓拍并记录图片待上传 |
| **作业全过程管控** | **作业前置准入检查** | `PreCheckDelegate::preMissionCheck` | 串联检查 OTA 状态、机器状态、安规故障、电池温度、电量、通道/基站连通、地图有效性、地图学习状态、光线暗、翻盖、RTK、关机状态、耗材提醒 |
| | **异构硬件动态流水线拼装** | `WorkingStateStart::onMission` | 自动区分在桩（`START_WORK_IN_BASE`）、在桩待确认（`START_WORK_IN_BASE_CHECK`）、桩外（`START_WORK_OUT_BASE`），屏蔽激光/纯视觉/RTK/机械臂/反光板差异 |
| | **运行期实时控制与打点** | `RunningDelegate` + `WorkingStateRunning` | 订阅 `/nav/cut`（按区域草高联动刀盘升降与启停）、`/nav/swing`（沿边偏摆伸出/收回）、`/nav/state`（两遍扫描防乱序更新区域状态、记录实时轨迹并插入 `double::max()` 跨区断线哨兵）；1Hz 统计时长、每 60s 扣减刀片耗材 |
| | **暂停守护与超时策略** | `PauseDelegate::checkPauseDuration` | 暂停立即停导航切 `IDLE_CTRL` 并存断点与障碍物；离桩暂停满 **15min** 关雷达省电；满 **1h** 电量足且非手动暂停则自动续割，否则脱困自动回充；满 **24h** 触发 `STOP` 彻底结束任务 |
| | **作业结算与后处理** | `WorkingStateFinish` / `WorkingProcess::missionFinishedProcess` | 校验完成面积（<65% 报 `INTERNAL_FAULT_AREA_LESS_65`）；执行 `STOP_WORK`（结束 SLAM、停导航、拉取雷达障碍物）；复位刀盘、更新下次旋转(+45°)/交叉(+90°)割草角度、上传工作记录与信号地图、触发 `FINISH_AND_DOCK` 自动回充 |
| **作业偏好配置** | **全局/分区域割草偏好** | `GET/SET PRE`、`GET PREI`、`SET PREP` | 维护效率模式（标准/高效/低速/疾速）、留草高度、角度模式（手动/旋转/交叉）、沿边开关/骑边/切割到边/圈数/沿边避障/安全模式、避障开关/档位/距离/AI 避障开关；支持作业中热修改通知 (`PRE_CHANGED`) |
| | **草坪保护（防伤草）与通道避障** | `GET/SET PROT`、`PATH`/`PATHI`/`PATHD` | 管理防伤草策略（充电/工作/重定位/入桩弧线或 U 形、`TASK_NAV_PROTECT_GRASS_MISSION`）及跨区窄通道避障开关，支持热更新 (`PROT_CHANGED` / `PRE_PATH_CHANGED`) |

---

### 职能域 2：地图全生命周期管理与空间数据中台

核心源码：[map_manager.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/core/map/map_manager.h)、[map.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/core/map/map.h)、[mapping_process.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/process/mapping/common/mapping_process.h)、[signal_map_manager.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/core/map/signal_map_manager.h)、[trap_location.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/core/map/trap_location.h)

| 职能子类 | 具体职能项 | 触发方式 / 协议指令 | 关键执行机制与模块交互 |
| :--- | :--- | :--- | :--- |
| **新建地图与建图采集** | **建图准备与校准** | `START_CALIBRATION (202)` | 进入 `STATE_MAPPING` -> `MAPPING_STATE_PREPARE`，执行 `START_CALIBRATION` 流水线（退桩、开传感器、SLAM 校准与启动建图、记录离桩位姿），并上报分步进度 |
| | **手动遥控绘制地图元素** | `REGION_START (211)` / `ISLAND_START (212)` / `PATH_START (213)` / `AREA_START (214)` | 分别驱动导航进入工作区边界、禁区/岛屿、窄通道、临时区域采集模式（纯视觉机型额外插入起点标记与原地旋转 `TASK_SLAM_START_POINT` + `TASK_NAV_MAP_SPIN`） |
| | **设点模式（巡航点/清洁点）** | `EDIT_POINT (222)` / `CRUISE_START (223)` / `CLEAN_START (224)` | 进入 `MAPPING_STATE_AREA`，在已有地图上重定位后通过 `TASK_NAV_CRUISE_POINT` / `TASK_NAV_CLEAN_POINT` 标定点位 |
| | **AI 辅助自动建图** | `AUTO_MAPPING (230)` / `EXIT_AUTO_MAPPING (231)` / `AUTO_MAPPING_TYPE (232)` | 进入 `MAPPING_STATE_AUTO`，调用 `START_AI_MAPPING` 开启 AI 草线识别、视觉分割/双目与后处理，订阅 `/nav/ai_map_error`、草线及绕障状态 |
| | **轮廓闭合、放弃与擦除** | `CLOSE_BOUNDRY (216)` / `CLOSE_BOUNDRY_COMBINE (226)` / `ABORT_CURRENT (217)` / `ERASE_START/CONFIRM/EXIT (227~229)` | 控制 SLAM 闭合边界、放弃当前未保存元素，或进入 `MAPPING_STATE_ERASE` 遥控局部擦除边界点并实时推送 `MappingErasePoseData` |
| | **建图保存、校验与融合** | `SAVE_MAP (203)` / `MAP_INTEGRATION (236)` / `MAPPING_DOCK (235)` / `EXIT_MAPPING (201)` | 执行 `SAVE_MAP_CREATE/EXTEND`（结束回环闭合 -> 生成路径 -> 地图校验 -> SLAM 存图 -> 中台落盘建图索引 -> 自动备份 -> 切定位态 -> 上报面积）；支持地图融合重构 (`MAPPING_STATE_INTEGRATION` + `GET LOST`) 与建图期回充 |
| **存量地图编辑与维护** | **多地图管理（支持 `MAP_MAX=2`）** | `SWITCH_MAP (200)` / `RENAME_MAP (210)` / `DELETE_MAP (207)` / `CLEAR_MAP (205)` | 管理 `/data/map` 下多地图槽位与 `map_manager.json` 元数据（创建/更新/备份时间、时区、建图 RTK 模式），切换地图时同步通知导航 `TASK_NAV_MAP_CHANGED` 与清理关联状态 |
| | **地图扩建** | `EXTEND_MAP (206)` | 在已有地图基础上增量扩展新草坪区域，区分 SLAM 地图有效（`START_EXTEND_MAP`）与无效（`START_EXTEND_MAP_SLAM_NOT_VALID`）两套流水线 |
| | **地图元素精细编辑** | `EDIT_MAP (204)` / `DIVIDE_REGION (220)` / `COMBINE_REGION (221)` / `DELETE_ELEM (218)` / `RENAME_REGION (219)` / `GENERATE_TRACK (233)` | 进入 `MAPPING_STATE_EDIT`，经 `EditMapTask` 向 `NAV_MAP_ORDER` 下发区域分割、区域合并、元素删除（联动清理计划表和通道配置）、区域改名及轨迹重算 |
| | **App 虚拟绘区与语义区** | `CUSTOM_ISLAND (215)` / `CUSTOM_SEMANTIC (234)` / `AI_OBS_AREA (17)` | 支持 App 端直接绘制直线/矩形/圆形/多边形/图案禁区、自定义语义区域，以及在待机态一键将 AI 识别障碍物转为禁区 (`TASK_NAV_AI_RESTRICT_AREA`) |
| | **地图备份与找回** | `BACKUP_MAP (208)` / `RETRIEVE_MAP (209)` | 线程池异步备份与还原整套地图目录（`TASK_BACKUP_MAP*` / `TASK_RETRIVE_MAP*`）；备份索引独立，支持**删除地图后再找回** |
| | **商业面积软限额管控** | `Initializer::initArea` / `MAPPING_CHECK (225)` | 按 SN 截取 `productNumber` 匹配 `productArea_` 档位（如 `G2529A` 600m² ~ `G2529F` 2000m²），建图前/中校验面积上限 |
| **空间数据查询与衍生图层** | **地图元数据与分片传输** | `GET MAPL` / `MAPI` / `MAPD` / `DOCK` / `OBS` / `AIOBS` / `REGD` | 提供地图列表、MD5 哈希缓存（避免重复读盘）、大地图 JSON 按偏移量分片拉取（适配 BLE/IoT MTU）、基站位姿、雷达/AI 障碍物及区域清洁状态查询 |
| | **被困位置记忆** | `TrapLocation` / `GET TRAP` | 记录并持久化机器在当前地图被困时的位姿坐标，供 App 展示及排查高风险点 |
| | **Wi-Fi / LTE 信号热力图** | `SignalMapManager`（挂载于 `tickCallbacks_[2]`） | 1Hz 采样机器定位坐标 `(pose.x, pose.y)` 与无线 RSSI，绘制 `WifiSignalMap` 与 `LteSignalMap` 热力图并在任务结束后自动加入 OSS 上传队列 |

---

### 职能域 3：自动回充、多策略出桩与充电管理

核心源码：[docking_process.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/process/docking/common/docking_process.h)、[working_state_dock.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/fsm/states/working/working_state_dock.h)、[mcu.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/mcu/common/mcu.h)、[monitor.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/monitor/common/monitor.h)

| 职能子类 | 具体职能项 | 触发方式 / 协议指令 | 关键执行机制与模块交互 |
| :--- | :--- | :--- | :--- |
| **多源回充编排** | **手动与自动回充触发** | `PAUSE_AND_DOCK (6)` / `STOP_AND_DOCK (7)` / `FINISH_AND_DOCK (509)` / `MAPPING_DOCK (235)` | 覆盖 10 种 `DockingReason`（用户触发、低电、低温、高温、雨淋、霜冻、勿扰、光线暗、待机/暂停/计划表超时）；自动回充均保留任务断点以便恢复后断点续割 |
| | **多形态智能出桩（Undock）** | `TASK_NAV_UNDOCK*` 族 | 根据硬件差异支持：普通退桩、退桩开雷达 (`UNDOCK_OPEN_LIDAR`)、退桩开相机 (`UNDOCK_OPEN_CAMERA`)、反光板识别退桩 (`UNDOCK_REFLECTOR`)、机械臂协同退桩 (`UNDOCK_ARM`)、桩内位姿确认 (`CHECK/CONFIRM_POSITION`) 与强制退桩 (`FORCE_UNDOCK`) |
| | **回充流水线与基站变更适配** | `START_DOCK_IN/OUT_BASE` / `TASK_NAV_GETDOCK` / `TASK_NAV_TRACK_BASE_CHANGE` | 回充前收刀盘 (`TASK_RETRACT_CUTTER`)、下发防伤草与通道配置、重定位后发 `DOCK_ORDER`；若识别到充电桩移动则触发路径轨迹重算 |
| **失败自救与旁路接管** | **回充失败重试与盲导航兜底** | `RE_DOCK (505)` / `RE_DOCK_UNDOCK (506)` / `DockingProcess::handleNavDockFailed` | 按 `DeviceInfo::maxDockCnt`（默认 3 次）自动重试；支持纯视觉机型失败后退桩重对准、盲导航准备 (`prepareForBlindNavigation`) 及失败超限上报 `INTERRUPT_ALM_DOCK_FAIL` |
| | **极片接通旁路放行与中止回充** | `BASE_CONNECTED (501)` / `STOP_DOCKING (13)` | `BASE_CONNECTED` 列入 `alwaysSeizeOrders_` 避免冲刺撞桩瞬间误杀在途回充任务；`STOP_DOCKING` 执行 `STOP_DOCK` 流水线安全退出回充态 |
| **充电策略管控** | **自定义充电时段与限充** | `ConfigManager::setChargingTime` / `Monitor::checkCharging` | 1Hz 监测自定义充电窗口（避峰充电）与电量上限，动态下发 `Mcu::chargingCtrl(on)` 控制 MCU 充放电通断 |
| | **在桩极低电异常监控** | `Mcu::checkLowBatteryInBase` | 检测机器在桩内电量 `< 2%` 且无法充电的异常工况，触发 `INTERNAL_MSG_LOW_BATTERY_IN_BASE` 保护告警 |

---

### 职能域 4：预约调度与环境感知联动（计划表 / 雨淋 / 天气 / 日照）

核心源码：[schedule.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/schedule/common/schedule.h)、[schedule_table.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/schedule/common/core/schedule_table.h)、[rain_detection.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/rain_detection/common/rain_detection.h)、[weather.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/weather/common/weather.h)

| 职能子类 | 具体职能项 | 触发方式 / 协议指令 | 关键执行机制与模块交互 |
| :--- | :--- | :--- | :--- |
| **预约计划表管理** | **计划表与任务项增删改查** | `SCHDI` / `SCHDS` / `SCHDC` / `SCHDD` / `SCHDR` / `SCHEDULE_START/STOP` | 支持按地图管理多张 `ScheduleTable`，涵盖总开关、任务级开关、星期位图、起止时间窗（分钟）、断点续割开关及断点保留天数 (`resumeKeep`)；支持 **全局、区域、沿边、巡点、巡边** 5 类预约任务 |
| | **1Hz 预约触发、抢占与到期收尾** | `Schedule::onTick` -> `checkScheduleTime()` / `SCHEDULE_TIMEOUT (510)` | 对时完成后 1Hz 扫描当日待执行任务并自动下发 `START_TYPE_SCHEDULE` 指令；借助 `Utilities::exceptionSeize` 可**破例抢断返航中的回充任务**；超出预约结束时间窗触发 `SCHEDULE_TIMEOUT` 自动收尾返航 |
| | **预约冲突/跳过原因上报** | `INTERRUPT_MSG_*_NO_SCHEDULE` 族 | 若触发时刻处于低电、雨淋、霜冻、勿扰、急停、翻盖、故障、工作中、遥控中、地图未学习、光线暗或时间不足，跳过执行并精确上报对应提示码；删除地图区域时联动清理关联计划项 (`onRegionDelete`) |
| | **计划表与机身屏幕双向同步** | `Schedule::updateToScreen` / `scheduleScreenSwitch` | 开机及变更时通过 `UI_SCHEDULE` 同步计划表槽位至屏幕，并响应屏幕端直接开关计划表 |
| **雨淋保护** | **多源雨淋检测与灵敏度调节** | `GET/SET WRP` / `GET RPET` / `/rain_detection/order` / `MCU_RAIN_SENSOR` | 支持三种检测源：`RAIN_SENSOR`（MCU 硬件探针）、`LIDAR_DETECT`（雷达雨滴识别）、`WEATHER_FORECAST`（天气预报）；支持开关、避雨延时时长与灵敏度配置 |
| | **避雨返航与延时自动续割** | `RainDetection::onRainDetection` / `onRainProtectionTimeout` | 下雨触发 `INTERRUPT_MSG_RAIN_DOCK` 暂停作业回充并启动 `rainTimer_`（对外可查剩余时间 `RPET`）；雨停倒计时结束后自动唤醒断点续割 |
| **天气与日照保护** | **24h / 7d 天气预报拉取与缓存** | `GET/SET WRF` / `WFS` / `SET WINFO` / `GET/SET LOCN` | 依据当前经纬度 (`LOCN`) 通过 `IotClient` 拉取或接收 App 下发的 24 小时逐时天气及 7 日预报并落盘，驱动恶劣天气防护（支持 `ifForceRainWork` 手动强制雨天作业覆盖及 `MOCK_WEATHER` 调试） |
| | **日出日落计算与夜间光线保护** | `SunCalculator` / `Weather::onLightCheckTimerCallback` | 结合日出日落时间判定昼夜/光线暗：夜间禁止纯视觉机启动或触发 `INTERRUPT_MSG_DIM_LIGHT_DOCK` 自动回充，并支持切换 `TASK_SLAM_NIGHT_MODE` |
| | **霜冻保护** | `GET/SET FDP` / `INTERRUPT_MSG_FROZEN_*` | 电池低温或环境霜冻条件下触发保护返航及禁止启动预约计划，温度恢复后解除 (`Mcu::onFrozenProtectionEnd`) |

---

### 职能域 5：RTK 差分定位与 GNSS 防盗电子围栏

核心源码：[rtk.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/rtk/common/rtk.h)、[state_rtk_scan.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/fsm/states/state_rtk_scan.h)、[lte_controller.cpp](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/network/common/lte_controller/lte_controller.cpp)、[gnss_anchor.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/core/map/gnss_anchor.h)、[gnss_uploader.cpp](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/upload/common/uploaders/gnss_uploader.cpp)

| 职能子类 | 具体职能项 | 触发方式 / 协议指令 | 关键执行机制与模块交互 |
| :--- | :--- | :--- | :--- |
| **RTK 差分定位控制** | **RTK 启停、模式切换与授时** | `RTK_POWER (19)` / `RTK_MODE (20)` / `TASK_RTK_SYNC_TIME` | 经 `RTK_CTRL_ORDER` (`/rtk_ctrl` <-> `/rtk_ctrl_resp`) 控制 RTK 上电 (`"on"`)、切换网络差分 `NRTK` / 电台基站 `RTK` (`"mode"`) 及卫星授时 (`"sync_time"`)；建图保存时将当前 RTK 模式绑定至地图配置 |
| | **RTK 电台基站扫描、配对与校验** | `RTK_SCAN (23)` / `GET RTK_SCAN` / `RTK_PAIR (22)` / `RTK_VERIFY (24)` | 进入 `STATE_RTK_SCAN` 执行 `TASK_RTK_SCAN_ON/OFF`，订阅 `/rtk_scan` 收集周边 LoRa ID / Net ID 列表供 App 拉取，执行配对 (`TASK_RTK_PAIR`) 与链路校验 (`TASK_RTK_VERIFY`) |
| | **RTK 定位质量监控与失锁告警** | `Rtk::onRtkState` (`/rtk_state`) / `Rtk::onTick` | 解析 6 种 `RtkLocateState`（无效/单点/差分/固定解/浮点解/惯导）与卫星数并写入 21 字节心跳包；持续非固定解超阈值（建图 30s / 作业与回充 60s）触发 `INTERRUPT_MSG_RTK_LOST` |
| | **RTK 录包与区域调试** | `GET/SET RTKBAG` / `SET RTK_REGION` | 启停 RTK 轨迹录制 (`sendRtkOrderOnce("track")`) 及写入调试区域文件 |
| **GNSS 卫星定位与防盗围栏** | **GNSS / RTK 经纬度实时采集** | `/hwa/gnss_location`（通用 4G 机） / `/rtk_location`（`G2563` 等 RTK 机） | 解析经纬度、定位标志 `fix` 与卫星数 `stars`（过滤 `fix<=2` 或 `stars<=3` 的弱信号） |
| | **GPS 位置云端定时/位移上报** | `GnssUploader::update` (`ConfigManager::setGpsUploader`) | 开启定位开关且绑定 SIM 卡 ID 后，每 **5 分钟** 或 Haversine 球面位移 **> 200 米** 自动调用 `IotClient` POST `/dreame-mower-service-device/location/addRecord` 上报位置 |
| | **基站 GNSS 锚点标定与防盗电子围栏** | `GnssAnchor` / `Map::CheckGnsOutMap` / `ATA` | 在桩期间自动采样标定基站经纬度锚点；开启越界防盗 (`outOfMapAlarm`) 后，离桩状态一旦偏离电子围栏阈值（**100m**）即触发 `INTERRUPT_SEC_OUTOFMAPRANGE` 上报云端并拉响高音量防盗语音；回桩或无 4G 超过开机 100s 自动清除/复位 |

---

### 职能域 6：MCU 与底盘 / 执行机构硬件控制（HWA 桥接）

核心源码：[hardware_manager.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/core/data/hardware_manager.h)、[mcu.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/mcu/common/mcu.h)、[motion_delegate.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/mcu/common/delegate/motion_delegate.h)、[arm_delegate.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/process/working/common/delegate/arm_delegate.h)、[types.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/core/common/types.h#L70-L334)

| 职能子类 | 具体职能项 | 通信协议 / 接口 | 关键执行机制与模块交互 |
| :--- | :--- | :--- | :--- |
| **HWA 硬件桥接** | **MCU 二进制协议收发与版本同步** | `/hwa/main`、`/hwa/request`、`/hwa/system` | `HardwareManager` 负责解包分流 `MCU_SIGNAL`/`BATTERY`/`CTRL`/`BUTTON`/`RTC`/`VERSION`/`RAIN_SENSOR`/`UI_*`/`LIGHT` 等 20+ 类硬件帧至对应业务模块，并握手同步 17 字节 MCU 固件版本 |
| **底盘运动控制** | **运动控制权仲裁与速度下发** | `MotionDelegate`（`/ctrl_mode`、`/biz_vel`、`MCU_MOTION_CTRL`） | 管理 `IDLE_CTRL`（空闲）、`BIZ_CTRL`（中台遥控直驱）、`NAV_CTRL`（导航接管）三态切换；20Hz 驱动线速度/角速度与平滑加减速 (`smoothMotionCtrl`)；支持限速/限功率模式 (`setLimitMode`) |
| **割草执行机构** | **多刀盘启停、转速与看门狗急停** | `Mcu::onCutterControl`（`CTRL_LEFT/RIGHT_CUTTER`） | 控制左右/中/修边刀盘启停、转速及每次任务交替正反转（均匀磨损刀片）；内置 **20Hz 失联看门狗**（作业态 **2s** / 遥控态 **0.5s** 未收到刷新自动刹停刀盘） |
| | **刀盘升降与偏摆电机控制** | `liftMotorCtrl` / `prepareSwingCtrl` / `retractCutter` / `resetLift` / `resetSwing` | 按草高档位精确调节刀盘高度、按沿边标志控制偏摆电机伸缩、回充/关机前收起刀盘，开机首次执行摆臂校准或升降复位，累计统计升降/偏摆动作与故障次数 |
| | **机械臂协同控制（机械臂机型）** | `SET ARM` / `ArmDelegate`（`/robotic_arm_control`、`/reach`、`/can_go`） | 控制机械臂伸出与收回，监控到位超时，通过 `/can_go` 与导航协同确保机械臂完全收回后再行车 |
| | **电机堵转清障与解锁** | `clearWheel/Cutter/Lift/SwingFault` / `unlockMotor` | 针对驱动轮、割草电机、升降电机、偏摆电机故障按窗口统计频次，执行限次自动反转/清障自恢复与电机解锁 |
| **电池与电源管理** | **BMS 电量/温控/充放电监测** | `MCU_BATTERY` / `MCU_BATTERY_INFO` / `GET/SET BAT` | 解析电量、电压、电流、温度及充放电曲线；监测高温告警(49℃)/过热保护(60℃)/低温保护(6℃)；按可配阈值执行低电回充(10%~25%)、断点续割(80%~100%)、低电报警(10%)、保护关机(5%) |
| | **系统开关机、重启与出厂重置** | `SHUTDOWN (500)` / `UNDOCK_SHUTDOWN (513)` / `reboot` / `resetDevice` | 处理软关机、旋钮关机、在桩先退桩再关机、自动重启，以及三档恢复出厂设置（`RESET_ALL` 全清、`RESET_DATA` 保留耗材、`RESET_NO_PINCODE` 保留 PIN 码） |
| **硬件 IO 与按键** | **全量安规/传感器 IO 解析与算法状态广播** | `MCU_SIGNAL` -> `pubStatus_` (`/biz/status`) | 解析抬起、翻滚、左右撞板、急停、霍尔、浓密草坪、左右轮过载、打滑、刀片动平衡丢失、IMU 异常及四驱/集草/滚刷/倒草/修边扩展电机状态；汇总打包 `BizStatus` 广播给算法节点 |
| | **物理按键与组合键识别** | `MCU_BUTTON` (`ButtonType`) | 解析 13+ 种单键/组合键/长按事件（启停、回充、返回、确认、旋钮 3s 配网、5 次短按低电模式、童锁键、忘记 PIN 组合键）并转换为内部事件 |

---

### 职能域 7：感知外设与 AI 视觉安防管控

核心源码：[lidar.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/lidar/common/lidar.h)、[camera.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/camera/common/camera.h)、[monitor.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/monitor/common/monitor.h)、[utilities.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/fsm/utils/common/utilities.h#L120-L139)

| 职能子类 | 具体职能项 | 通信协议 / 接口 | 关键执行机制与模块交互 |
| :--- | :--- | :--- | :--- |
| **激光雷达管控** | **上下电、模式切换与状态监控** | `/lidar_power`、`/lidar_state`、`LIDAR_MODE_ORDER`、`GET LIDAR_STATE` | 兼容禾赛 (`HESAI`)、览沃 (`LIVOX`)、蓝海 (`BLUESEA`)；支持待机/暂停超时关雷达省电、定位模式与回充模式动态切换、解析遮蔽/脏污/高温(分有图无图)/烧毁/异常故障码及开机自检结果上报 |
| **相机与实时视频** | **相机电源、图传鉴权与补光灯** | `/camera_power`、`/camera_state`、`/dmrtcm_visitor`、`WATCH_VEDIO (400)` | 开关相机电源并监测脏污/遮蔽/异常；通过 `QUERY_LICENSE` / `processVendor` 拉取并持久化实时视频平台凭证；监测视频观看访客数与超时自动回收；看视频或巡航时联动控制相机补光指示灯 |
| **AI 视觉与双目深度** | **算法节点按需加载与启停编排** | `AI_SEG/DET/POST/POST_DET/CAPTURE/FEAT_ORDER`、`SGM_ORDER` | 在流水线中按机型编排视觉特征提取 (`AI_FEAT`)、双目深度 (`SGM`)、草线语义分割 (`AI_SEG`)、障碍物检测 (`AI_DET`) 与后处理 (`AI_POST`) 的动态加载、推理与休眠释放 |
| | **AI 障碍物识别、自动抓拍与推送** | `GET/SET AOP` / `GET AIOBS` / `PROPERTY_MAPO` | 订阅 `/aidet/obs_detect_info`，识别 **人、猫、狗、刺猬、水管、喷头、粪便、网球、其他** 共 9 类物体；保存本地照片、写入地图障碍物表、实时推送给 App，并定期清理超量本地抓拍图 |
| | **AI 人形安防入侵告警** | `GET/SET REC` / `Monitor::checkAiSecurity` / `onAiSecurity` | 按场景（待机/割草/回充/巡航）和灵敏度（低/中/高）动态启停人形检测；识别入侵后触发 `INTERRUPT_SEC_INTRUDER`、保存并上传现场照片及执行语音驱离/告警 |

---

### 职能域 8：异常中断中枢、安全防盗与系统健康监控

核心源码：[interrupt.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/interrupt/common/interrupt.h)、[interrupt_types.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/data/interrupt_types.h)、[monitor.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/monitor/common/monitor.h)、[config_manager.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/core/config/config_manager.h)

| 职能子类 | 具体职能项 | 通信协议 / 接口 | 关键执行机制与模块交互 |
| :--- | :--- | :--- | :--- |
| **统一中断与故障中枢** | **百余种故障/事件统一归口与旁路分发** | `Interrupt::update`（故障 `0~200`） / `notify`（内部消息 `>200`） | 维护边沿状态缓存与机型差异化属性表：自动更新心跳 80bit 故障位图、按消息告警开关 (`MSG_ALERT`) 与勿扰过滤上报 IoT `PROPERTY_FAULT`，并同步通知 `Record`/`Schedule`/`Led`/`Voice`/`Screen`/`Rain`/`Weather`/`Mcu` |
| | **故障转内部动作指令** | `Interrupt::convertInterruptToOrder` | 按 `PRI_SUGGESTION` / `MINOR` / `MAJOR` / `CRITICAL` 自动映射为 `NORMAL` / `IMPORTANT` / `EMERGENCY` 优先级内部 `ActionOrder` 注入状态机，实现急停/抬起/翻滚立即停机锁 PIN、低电/雨淋自动回充 |
| | **故障屏蔽、自动清错与安规解锁** | `CLEAR_FAULT (11)` / `Utilities::clearFault` / `Mcu::clearSafetyLock` | 支持按状态切换自动清理历史非持久告警 (`stateClearFaultMap_`)、用户主动清错、临时屏蔽指定中断 (`block/unblock`) 及解除 MCU 安规锁 |
| **整机防盗与安全锁** | **PIN 码加密校验与防暴力破解** | `GET/SET PIN` / `Screen::authPinCode` / `PinCodeConfig` | 采用 SHA-256 摘要存储；连续输错 5 次锁定 **1 小时** 且持久化 `blockTime`（重启/校时均持续生效）；支持 App/按键忘记 PIN 流程及关机前 PIN 码验证 |
| | **抬起防盗、远程锁机、童锁与找车** | `ATA` / `LOCK_DEVICE (12)` / `CLS` / `FIND_DEVICE (9)` | 支持开启抬起防盗警报、App 远程锁定机器、实体按键/屏幕童锁自动上锁、以及找车状态无关快捷语音播报 |
| **系统健康与运维监控** | **算法异常与丢定位监测** | `Monitor::onSlamFault` / `onNavFault` / `onSgmFault` / `Pose::checkLostLocation` | 订阅 SLAM/Nav/SGM 异常话题并翻译为标准中断；持续监测里程计断流触发丢定位保护 (`LOST_LOCATION`) |
| | **时段策略监控（勿扰 / 夜间低速）** | `GET/SET DND` / `GET/SET LOW` / `Monitor::onTick` | 1Hz 监控勿扰时段（自动返航、静默播报与告警过滤）与低速安静模式时段（动态限速） |
| | **内存水位与 Crash 监测** | `Monitor::checkMemoryUsage` / `checkCrash` | 低频巡检系统内存占用（默认 85% 告警 / 80% 恢复，按机型可配）并上报埋点；监控 Crash 日志生成自动打包上传 (`OSS_TYPE_CRASH_PACK`) |
| | **耗材寿命统计与保养提醒** | `GET/SET CMS` / `ConfigManager::updateConsumables` | 统计并持久化刀片磨损时长、基站清洁周期、整机保养周期，到期触发 `INTERRUPT_CONSUMABLES_*` 提醒，支持更换后清零重置 |

---

### 职能域 9：本地人机交互（机身屏幕、多语言语音、机身灯效）

核心源码：[screen.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/screen/common/screen.h)、[pagelist.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/screen/common/pages/pagelist.h)、[voice.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/voice/common/voice.h)、[led.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/led/common/led.h)

| 职能子类 | 具体职能项 | 通信协议 / 接口 | 关键执行机制与模块交互 |
| :--- | :--- | :--- | :--- |
| **机身屏幕交互** | **多形态屏幕与 30+ 页面栈管理** | `Screen`（`UI_INFO` / `UI_INTERFACE` / `UI_OPERATE` / `UI_VERSION` / `UI_SCHEDULE`） | 兼容带翻盖点阵屏、无翻盖屏及 LCD 彩屏（如 `YC2511`）；管理初始化、语言选择、PIN 输入/校验、锁定倒计时、主菜单、作业/暂停/进度、回充/充电、建图、遥控、计划表、设置、设备信息、告警、重置、OTA、工程模式等 30+ 页面 |
| | **串口分片通信与可靠同步** | `Screen::sendPendingMsg` / `checkPageResponseTimeout` | 20Hz 发送 SN/版本/计划表等大数据分片队列；1Hz 监测页面切换应答超时并自动重发；每 30s 全量同步状态图标、电量、信号格数、草高、音量、语言等信息；识别翻盖开合状态 |
| **多语言语音播报** | **16 国语言与 6 级抢占队列** | `GET/SET LANG` / `VOL` / `VOICE` / `Voice::play` | 支持 16 种语音/文本语言及 4 类语音分类开关（流程/工作/特殊/错误）；6 级优先级抢占（`PROCESS_FLOW` < `WORKING_MSG` < `SPECIAL_STATUS` < `FAULT` < `ALWAYS` < `ANTITHEFT`）+ 同级防打断规则；独立后台线程调用 `ogg123` 播放，防盗警报自动满音量播报并在结束后恢复用户音量 |
| **机身状态灯效** | **灯带/面板灯仲裁与自定义灯效** | `GET/SET LIT` / `SET LIGHT` / `Led::onTick` | 兼容灯带 (`StripLightCtrl`) 与三联面板灯 (`PannelLightCtrl`：状态/锁定/联网)；20Hz 按四级优先级（普通 < 偏摆 < 充电 < 故障）统一裁决输出；支持自定义亮灯时间窗及待机/工作/充电/故障分场景独立开关 |

---

### 职能域 10：多通道通信、网络融合管理与设备配网

核心源码：[data_manager.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/core/data/data_manager.h)、[protocol_parser.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/core/transport/channel/protocol_parser.h)、[iot_process.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/process/iot/common/iot_process.h)、[network.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/network/common/network.h)、[wlan_controller.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/network/common/wlan_controller/wlan_controller.h)、[lte_controller.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/network/common/lte_controller/lte_controller.h)

| 职能子类 | 具体职能项 | 通信协议 / 接口 | 关键执行机制与模块交互 |
| :--- | :--- | :--- | :--- |
| **双外部通道与协议归一** | **BLE 蓝牙二进制帧收发与拆包** | `/ble/cmd`、`/ble/state`、`/ble/resp`、`/ble/notify` | `BtChannel` + `ProtocolParser` 拆解 `GET`/`SET`/`ACTION`/`REMOTE` 四类紧凑二进制帧为统一内部 JSON，并将任务执行结果压缩编码为 7 字节二进制头回传 |
| | **IoT 云端 UDP 桥接与物模型适配** | UDP `127.0.0.1:50000 <-> 40000` (`dmiot`) | `IotChannel` + `IotProcess` 对接小米/追觅物模型：支持属性查询 (`get_properties`)、App 插件指令透传 (`siid=2, aiid=50`)、云端/语音快捷动作 (`siid=5, aiid=1~5`)、日志打包指令及各类属性/事件/云端查询编码 |
| | **高频心跳与实时位姿推送** | `HeartBeat` / `Pose`（`DataManager::onTick`） | **心跳**：21 字节二进制包（状态/故障位图/电量/RTK/Wi-Fi/4G RSSI），状态跳变即推 + 按介质分级节流（BLE 1s / Wi-Fi 5min / 4G 30min）；**位姿**：支持普通、建图（含面积）、擦除、作业（含实时轨迹点/区域/任务ID/进度/面积）四类紧凑帧 |
| | **多通道高可靠送达与断网重传** | `REPORT_PARAM_NEED_ANOTHER_CHANNEL` / `NEED_RESEND` / `WIFI_ONLY` | 原通道断连自动切另一通道补发（带防乒乓位剥离）；IoT 断网时入 `pending_` 队列（最多 64 条 / 保留 1h）并在重连后 1Hz 自动补发；非紧急大数据支持仅 Wi-Fi 上报省 4G 流量 |
| **多网融合连接管理** | **Wi-Fi + 4G 自动优选与容灾切换** | `Network::update` / `Pinger` / `/hwa/network_ctrl` | 内置网络管理状态机，1Hz 通过 DNS `Pinger` 探测连通性，自动在 WLAN 与 LTE 间择优并防抖动切换；OTA 升级期间强制锁定 WLAN 默认路由 |
| | **Wi-Fi 配网与网络列表操作** | `GET NET` / `NET (14)` / `TASK_NET_SCAN/ADD/SWITCH/DELETE` / `/wpa_cmd` | 交互 `wpa_supplicant` 扫描周边 SSID、添加/切换/删除已存 Wi-Fi，上报当前 IP/SSID/RSSI 及信号格数 |
| | **4G 模组监控与 SIM 卡绑定** | `/hwa/4GInfo`、`/hwa/4GReset`、`/biz/4g_service_failure`、`CardInfoManager` | 解析 GSM/WCDMA/LTE 制式与信号强度、管理 SIM 卡号持久化及自动上报云端绑定、统计服务失败次数并支持 4G 异常复位 |
| **蓝牙配网流程** | **首次配网与重新配网状态机** | `PAIR_NET (1)` / `APP_ENTER (0)` / `EXIT_PAIR_NET (18)` / `BT_CHANGED (504)` | 进入 `STATE_PAIR_NET`（支持从待机/工作/建图/遥控状态触发），引导蓝牙握手与 Wi-Fi 配网，反馈配网状态与结果语音/页面，超时自动退回待机 |

---

### 职能域 11：云端文件上下行、OTA 固件升级与埋点日志

核心源码：[upload.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/upload/common/upload.h)、[upload.cpp](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/upload/common/upload.cpp)、[download.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/download/common/download.h)、[track.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/track/common/track.h)、[iot_client.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/core/upload/iot_client/iot_client.h)

| 职能子类 | 具体职能项 | 触发方式 / 协议指令 | 关键执行机制与模块交互 |
| :--- | :--- | :--- | :--- |
| **云端文件上传** | **6 类 OSS 文件排队上传与指数退避重传** | `UPLOAD_FILE (10)` / `TASK_UPLOAD_FILE` / `GET OBJ` / `IotProcess::processPackLog` | 向云端申请预签名 URL (`QUERY_UPLOAD_URL`)，交由 `ThreadPoolManager` + CURL 异步上传，1Hz 巡检 `file_pending_` 队列（按失败次数指数退避，最多 64 条 / 失败 5 次淘汰），涵盖：<br/>① 运行日志包（全量/系统日志 `PackLog`）<br/>② Crash 崩溃包<br/>③ 作业记录与轨迹包（`MissionLog` 开机自动扫盘补传）<br/>④ 3D 地图文件（含进度上报 `PROPERTY_3D_MAP_PROGRESS`）<br/>⑤ Wi-Fi 与 LTE 信号热力图<br/>⑥ 巡航与安防抓拍照片 |
| | **AI 避障障碍物照片按需上传** | `IotProcess::processPhotoRequest` / `UploadAiObs` | 响应云端/App 点查图片请求，通过 `IotClient`（HTTPS + Token 认证刷新）上传对应障碍物抓拍照片 |
| **云端资源下载** | **多语言语音包下载与安装** | `DOWNLOAD_FILE (16)` / `TASK_DOWNLOAD_FILE` | 通过 `DownloadVoice` + `HttpDownloader` 在线程池下载多语言语音资源包，1Hz 读取原子进度上报 `PROPERTY_VOICE_PROGRESS` |
| **OTA 固件升级** | **手动 OTA 升级控制** | `OTA (8)` / `/biz_ota_req`、`/biz_ota_resp`、`/hwa/ota_state` | 校验升级前提（`preOtaCheck`：电量/状态/MCU 版本/Wi-Fi），透传控制 OTA 守护进程，监控下载/解包/MCU/SOC 升级步骤并上报状态与进度 |
| | **夜间静默自动 OTA 与静默重启** | `Monitor::checkAutoOta` / `QUERY_CHECK_AUTO_UPDATE` | 支持开启静默升级开关，在夜间自动生成随机升级窗口并向云端查询更新；满足条件则触发静默升级或定时静默重启，失败上报 `PROPERTY_AUTO_OTA_OR_REBOOT_FAIL` |
| | **升级后冷启动结果核验** | `StateInit::onEnter` / `InitProcess::checkOtaResult` | 重启开机识别 `NORMAL_OTA_FILE`/`SILENT_OTA_FILE`，校验返回码与开机自检 6 类 `OtaFailedReason`（HWA/对时/文件/从机超时/MCU/算法节点），播报并上报最终 OTA 事件 (`EVENT_OTA`) |
| **埋点与失败诊断日志** | **业务与硬件事件埋点上报** | `/biz/track` / `Track::onInternalRequest` / `PROPERTY_TRACK` | 汇聚各业务模块与算法节点的埋点事件，按事件类型 `max` 次数节流，区分强制重传或仅 Wi-Fi 上报云端（如任务失败、4G 数据、内存告警、雷达自检等） |
| | **原子任务失败本地审计日志** | `Track::logFail` (`/data/log/biz2/task_fail.log`) | 基于异步 `spdlog` 记录所有失败 `BaseTask` 的指令名、步骤号、当前状态与附加错误信息，便于售后日志包回溯定位 |

---

### 职能域 12：冷启动装配、时间同步、标定、产测、录包与杂项基础设施

核心源码：[main.cpp](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/main.cpp)、[initializer.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/initializer/common/initializer.h)、[init_process.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/process/init/common/init_process.h)、[time_manager.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/core/timer/time_manager.h)、[data_process.cpp](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/process/data/common/data_process.cpp)、[diagnostic.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/diagnostic/common/diagnostic.h)、[rosbag_process.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/process/rosbag/common/rosbag_process.h)

| 职能子类 | 具体职能项 | 触发方式 / 协议指令 | 关键执行机制与模块交互 |
| :--- | :--- | :--- | :--- |
| **进程启动与多机型装配** | **设备静态信息提取与产品线归一** | `DeviceInfo::instance()` / `ModuleManager` / `GET DEV` | 读取 `/etc/hostname`（自动判定 Debug 固件开启 Verbose 日志）、`/etc/os-release` JSON、SN/DID/KEY/MAC；按 SN 截取面积档位 `productNumber`；将商业马甲型号归一为基准机型并绑定 28 个业务模块 |
| | **九步分层初始化与冷启动自检** | `Initializer::init` -> `StateInit` + `InitProcess` | 依次完成设备能力配置、面积限额、BLE/IoT 通道、算法 Topic/共享发布者、线程池、Core 底座、业务模块、HSM 状态树、产测任务注册；开机在 `STATE_INIT` 执行三阶握手（HWA -> RTC 对时 -> MCU 版本 -> UI 版本 -> Nav/SLAM 就绪 -> 计划表/灯效 -> OTA/静默重启判断 -> 开机音乐等待 -> 刀盘复位 -> 首次 PIN 引导），内置 **30s 超时 Fail-Open 防变砖** 降级进入 `STATE_IDLE` |
| **系统时钟与时间同步** | **20Hz 单调主节拍与跨线程归并** | `TimeManager::onTick` / `addThreadTaskCallback` | 提供抗墙钟跳变的 50ms `SteadyTimer` 主循环脉冲，并在每帧末尾以锁分离方式将线程池异步 I/O 回调安全归并回主线程 |
| | **开机硬件 RTC 双向对时校验** | `InitProcess::fetchMcuTime` -> `TimeManager::onHwaRTCMsg` | 开机主动向 HWA 读取 MCU RTC 时间 -> 回写同步系统时间 -> 200ms 后二次回读比对（差值 `< 2s` 判定成功并记录开机时间 `startTime`），超时 1s 自动重试 |
| | **App 校时与获取当前时间/时区** | `SET TIME` / `GET TIME` / `DataProcess::onTime` | **获取时间**：返回当前系统时区名 `tz` 与 Unix 时间戳 `time`；**设置时间**：普通模式校验处于 `INIT/IDLE`、非 OTA、非回充、感知外设关闭且与当前地图时区一致后更新系统时区与 RTC；支持 `force=1` 强制校时（自动停 SLAM、关传感器并同步更新已建地图时区）；`G2563` 等 RTK 机型覆写为 `onTimeWithoutSync`（仅改时区不覆盖 RTK 授时） |
| | **云端/本地自动校时与回桩回写 RTC** | `QUERY_LOCAL_TIME` -> `IotProcess::processTime` / `Mcu::checkMcuTimeSynce` | 支持从本地 `dmiot`/云端拉取时间更新系统与 MCU RTC，以及回桩时将系统时间回写校准 MCU RTC (`updateMcuRtc`) |
| | **时区、夏令时与 PIN 锁时间补偿** | `GET/SET DLS` / `calTimeZone` / `modifyPinLockTime` | 支持 15 分钟粒度的时区偏移换算、夏令时/冬令时配置；系统时间跳变时按时间差同步平移 PIN 码锁定截止时间，防用户改时间绕过 1 小时防爆破锁 |
| **远程手动遥控** | **实时遥控行驶与割草** | `REMOTE (2)` / `REMOTE_PARAM (15)` / `DataProcess::onRemoteData` | 进入 `STATE_REMOTE`（在桩先退桩、关雷达、切 `BIZ_CTRL`），快路径无队列直驱线速度/角速度与刀盘启停，支持遥控调草高与偏摆，超长时间无操作自动退出 |
| **传感器标定与研发调试** | **相机-雷达联合标定 & 售后自标定** | `CAM_LIDAR_CALIB (252)` / `SET CHECK (mode=2/3)` | 支持待机态发起相机-雷达联合标定 (`TASK_CAM_LIDAR_CALIBRATION`)；支持售后工具触发雷达自标定 (`SelfCalibration`) 与相机棋盘格/反光贴自标定 (`/camera_calib`) 并回报详细错误码 |
| | **开发调试与故障/天气注入** | `SET DBG` / `SET DEBUG_INTERRUPT` / `GET/SET MOCK_WEATHER` / `SET LIGHT` | 开关 `/data/debug.flag` 调试标志、注入/清除任意 `InterruptType` 联调故障、模拟天气代码测试雨淋保护、直接透传控制机身灯带 |
| **运行期录包管理** | **Rosbag / 导航 / RTK 录包控制** | `GET/SET ROSBAG` / `BAG` / `RTKBAG` / `RosBagProcess` | 按当前机型 Topic 列表在线程池异步启停系统 rosbag 录制（带原子防重入），以及独立开关导航录包 (`/record_bag_switch`) 与 RTK 录包 |
| **产测、售后诊断与展厅模式** | **工厂产测模式** | `FACTORY_TEST_MODE (515)` / `FACTORY_TEST_START (516)` / `/hwa/factory_test_start` | 进入 `STATE_FACTORY_TEST`，驱动产测定位/导航/割草/回充循环，实时监测抬起、撞板、电机 IO 异常计数并落盘 `/data/factorytest_result.json` |
| | **售后硬件自诊断框架** | `GET CHECKI` / `SET CHECK (mode=0/1)` / `Diagnostic` + `diagnosticCheck` | 注册按机型定制的**全自动检测**（割草电机、驱动轮、升降/偏摆电机、电池包、灯效、激光雷达点云）与**半自动检测**（抬起、急停、左右撞板、翻滚、各物理按键、翻盖），20Hz 驱动超时校验并通过 `PROPERTY_CHECK` 上报 BLE |
| | **展厅演示模式** | `ENTER_DISPLAY_MODE (517)` / `DISPLAY_START (518)` / `StateDisplay` | 面向线下门店展示，在 `STATE_DISPLAY` 中循环执行演示行驶、任务结束与自动回充，遇安规故障即停 |
| **配置持久化与仿真隔离** | **统一配置持久化管理** | `GET CFG` / `CFGI` / `IOT` / `ConfigManager` / `Config` | 负责 `persist_cfg`（耗材/PIN/坐标/标定标志）、`dev_cfg`（30+ 项整机配置）、`iot_cfg`、`preference`（分地图分区域偏好）及基站坐标的版本校验与持久化，并按机型覆写默认配置 |
| | **x86 仿真桩点支持** | `sim/sim.h` / `sim/sim.cmake` (`-DSIMULATION=ON`) | 提供退桩加速、雨淋计时接管、语音事件钩子、BLE 屏蔽等编译期宏桩，ARM 实机固件零开销 |

---

## 三、附录：模块架构、底层 RPC 与协议指令全景索引

### 附录 A：28 个业务模块职能与机型定制对照表

依据 [modules.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/modules.h) 与 [product_matrix.md](file:///Users/zmf/Project/codes/Mova/dreame/biz2/.context/maps/product_matrix.md)，中台运行时共激活 **28 个 `BaseModule` 业务模块**（另有 `modules/data` 承载全局数据结构）：

| 领域分类 | 模块宏 (`MODULE_*`) | 核心职责一句话概括 | 跨机型复用情况 |
| :--- | :--- | :--- | :--- |
| **引导与配置** | `MODULE_INITIALIZER` | 9 步系统装配、硬件能力位、算法 Topic 列表、面积档位表 | 100% 按机型派生 |
| | `MODULE_CONFIG` | 机型专属默认配置覆写（如 `G2563`/`G2584`/`YC2511`） | 高复用，3 款定制 |
| **核心编排（7 大 Process + Task + FSM Utils）** | `MODULE_INIT_PROCESS` | 冷启动硬件/RTC/版本/算法握手、OTA 校验、PIN 与刀盘初始化 | 100% 按机型派生 |
| | `MODULE_DATA_PROCESS` | 57 项 `GET` 查询 + 44 项 `SET` 设置同步分发、遥控直驱、动作入队 | 高复用，3 款定制 |
| | `MODULE_IOT_PROCESS` | IoT 物模型属性/动作/事件/查询转换与 `dmiot` 本地消息处理 | 100% 通用复用 |
| | `MODULE_MAPPING_PROCESS` | 建图流程策略（存图/闭合/AI 建图/SLAM 有效性判断） | 高复用，3 款定制 |
| | `MODULE_WORKING_PROCESS` | 割草作业全流程委托（启/运/停/机械臂、轨迹打点、参数填充） | 高复用，4 款定制 |
| | `MODULE_DOCKING_PROCESS` | 回充流水线选择、失败重试、盲导航与极片连接处理 | 高复用，3 款定制 |
| | `MODULE_ROSBAG_PROCESS` | 按机型异步启停系统 rosbag 录包进程 | 100% 通用复用 |
| | `MODULE_TASK` | 133 个原子 `BaseTask` 工厂 + 35~37 条 `TaskPipeline` 流水线表 | 100% 按机型派生 |
| | `MODULE_FSM_UTILS` | 9 个状态无关快路径动作、前置准入检查、单向 RPC、OTA/AI/清错工具 | 高复用，4 款定制 |
| **调度与环境** | `MODULE_SCHEDULE` | 多计划表持久化、1Hz 预约触发、冲突校验与屏幕同步 | 高复用，1 款定制 |
| | `MODULE_RAIN_DETECT` | 硬件/雷达/天气多源雨淋检测、灵敏度与延时避雨续割 | 4 款机型定制 |
| | `MODULE_WEATHER` | 24h/7d 天气拉取、日出日落天文计算、夜间光线暗保护 | 1 款机型定制 |
| **外设与感知** | `MODULE_MCU` | 底盘运动、刀盘/升降/偏摆控制、看门狗、BMS 电池、电源、IO/按键 | 100% 按机型派生 |
| | `MODULE_LIDAR` | 激光雷达电源、定位/回充模式切换、故障码解析 | 100% 通用复用 |
| | `MODULE_CAMERA` | 相机电源、实时视频鉴权与访客监控、补光指示灯 | 1 款机型定制 |
| | `MODULE_RTK` | RTK 定位状态监测、失锁超时告警、电台基站扫描缓存 | 100% 通用复用 |
| **本地交互** | `MODULE_SCREEN` | 串口分片协议、30+ 页面栈、翻盖检测、PIN 码校验与童锁 | 90% 按机型派生 |
| | `MODULE_VOICE` | 16 国语言、6 级抢占播放队列、`ogg123` 独立播报线程 | 100% 按机型派生 |
| | `MODULE_LED` | 灯带/面板灯 4 级优先级仲裁与自定义时间窗灯效 | 100% 按机型派生 |
| **安全与保障** | `MODULE_INTERRUPT` | 150+ 故障/事件查表、BLE/IoT 故障码映射、中断转内部指令 | 100% 按机型派生 |
| | `MODULE_MONITOR` | 算法异常订阅、勿扰/低速/充电/自动 OTA/内存/Crash/AI 安防监控 | 90% 按机型派生 |
| | `MODULE_DIAGNOSTIC` | 售后硬件全自动/半自动自诊断任务调度引擎 | 100% 通用复用 |
| **网络、云端与埋点** | `MODULE_NETWORK` | Wi-Fi + 4G 多网融合状态机、DNS 探活、SIM 卡绑定与 GNSS 防盗 | 1 款机型定制 |
| | `MODULE_UPLOAD` | 6 类 OSS 排队上传（指数退避重传）、日志打包、AI 障碍物照片直传 | 100% 通用复用 |
| | `MODULE_DOWNLOAD` | 多语言语音包异步下载与进度上报 | 100% 通用复用 |
| | `MODULE_TRACK` | 数据埋点节流上报 (`/biz/track`) 与原子任务失败本地日志记录 | 100% 通用复用 |

---

### 附录 B：中台与底层算法节点 16 条异步 RPC 通道清单

依据 [connections.cpp](file:///Users/zmf/Project/codes/Mova/dreame/biz2/core/transport/ros/connections.cpp) 与 [algorithm_topics.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/data/algorithm_topics.h)：

| 通道常量 | 请求 / 响应 ROS Topic | 主要承载业务职能 |
| :--- | :--- | :--- |
| `NAV_ORDER` | `/nav/order` <-> `/nav/order_resp` | 全局/沿边/区域/局部割草、巡航、自学习、出桩、停机、防伤草、通道避障、AI 禁区、障碍物拉取、产测 |
| `NAV_MAP_ORDER` | `/nav/map_order` <-> `/nav/map_order_resp` | 建图模式、边界/禁区/通道/临时区/设点、校验存图、切图、分割/合并/删除/改名、生成轨迹、擦除、获取桩点 |
| `DOCK_ORDER` | `/nav/order` <-> `/nav/docking_state` | 自动回充指令下发与回充状态/结果异步接收 |
| `SLAM_ORDER` | `/slam/order` <-> `/slam/order_resp` | 定位、重定位（普通/离桩/近桩/可变）、建图、扩建、自学习、校准、闭合、回环结束、存图、擦除、夜间模式、动态加载 |
| `SLAM_LIDAR_ORDER` | `/slam/lidar_order` <-> `/slam/lidar_order_resp` | 反光板识别与雷达定位协同 |
| `LIDAR_MODE_ORDER` | `/lidar_mode_ctrl` <-> `/lidar_mode_ctrl_resp` | 激光雷达定位模式与回充模式切换 |
| `RTK_CTRL_ORDER` | `/rtk_ctrl` <-> `/rtk_ctrl_resp` | RTK 开关、模式切换、授时、扫描、配对、校验、录包 |
| `SGM_ORDER` | `/sgm/order` <-> `/sgm/order_resp` | 双目深度估计模块使能 (`DoSgm`) 与休眠 (`Idle`) |
| `AI_SEG_ORDER` | `/aiseg/order` <-> `/aiseg/order_resp` | AI 语义分割（草坪边界自动建图）启停 |
| `AI_POST_ORDER` | `/aipost/order` <-> `/aipost/order_resp` | AI 自动建图后处理启停 |
| `AI_DET_ORDER` | `/aidet/order` <-> `/aidet/order_resp` | AI 障碍物检测与人形安防识别启停 |
| `AI_POST_DET_ORDER` | `/aipost/detect_order` <-> `/aipost/detect_order_resp` | AI 避障检测后处理启停 |
| `AI_CAPTURE_ORDER` | `AiDetOrderCapture` <-> `Resp` | 巡航与安防抓拍控制 |
| `AI_FEAT_ORDER` | `AiFeatOrder` <-> `Resp` | 纯视觉 VSLAM 特征提取模块加载与启停 |
| `NAV_LIDAR_SUB` *(单向订阅)* | `/nav/lidar` | 监听导航请求开启/关闭雷达指令 |
| `NAV_INTEGRATION_SUB` *(单向订阅)* | `/nav/map_rebuild_results` | 监听地图融合重构完成结果 |

---

### 附录 C：76 项同步 `GET / SET` 协议模式分类速查（`GetSetModeMap`）

依据 [message_mode.h](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/data/message_mode.h) 与 [data_process.cpp](file:///Users/zmf/Project/codes/Mova/dreame/biz2/modules/process/data/common/data_process.cpp#L47-L155)：

- **设备与系统配置**：`DEV`（设备信息）、`CFG`/`CFGI`（整机配置及摘要）、`IOT`（IoT 凭据）、`TIME`（时间与时区）、`DLS`（夏令时）、`LANG`（语言）、`VOL`（音量）、`VOICE`（语音分类开关）、`MSG_ALERT`（消息告警开关）、`CMS`（耗材）、`BAT`（充放电/低电阈值）、`DND`（勿扰时段）、`LOW`（低速时段）、`LIT`/`LIGHT`（灯效配置/直控）、`LOCN`（地理位置坐标）
- **割草与地图数据**：`PRE`/`PREI`/`PREP`（偏好配置/摘要/全局或自定义模式）、`PROT`（防伤草）、`PATH`/`PATHI`/`PATHD`（通道避障）、`CRUISEI`/`CRUISED`（巡航配置）、`MAPL`/`MAPI`/`MAPD`/`MAPBI`/`MAPBD`（地图列表/信息/分片/备份）、`DOCK`（桩点）、`OBS`/`AIOBS`（雷达/AI 障碍物）、`MISTA`/`MITRC`/`MIHIS`（任务状态/实时轨迹/累计历史）、`REGD`/`REGI`（区域清洁断点状态）、`TRAP`（被困点）、`LOST`（地图融合结果）、`STUN`（脱困自动回充）
- **计划表与环境**：`SCHDI`/`SCHDS`/`SCHDC`/`SCHDD`/`SCHDR`（计划表信息/开关/任务项/清空/断点保留天数/今日待做）、`WRP`/`RPET`（雨淋保护配置/剩余倒计时）、`FDP`（霜冻保护）、`WRF`/`WFS`/`WINFO`（天气预报开关/展示/数据下发）
- **安全、AI 与外设**：`PIN`（PIN 码验证/修改/忘记）、`ATA`（抬起与 GPS 出界防盗/GPS 上传）、`CLS`（童锁）、`AOP`（AI 避障自动拍照）、`REC`（AI 人形安防识别）、`NET`（Wi-Fi 与 4G 网络信息）、`OBJ`（已上传云端对象名）、`ARM`（机械臂控制）、`RTK_SCAN`/`RTK_REGION`（RTK 扫描结果/调试区域）、`LIDAR_STATE`（雷达开机自检状态）
- **产测、录包与研发调试**：`CHECKI`/`CHECK`（售后自诊断项目与启停/标定）、`BAG`/`RTKBAG`/`ROSBAG`（导航/RTK/系统录包控制）、`DBG`（调试模式）、`DEBUG_INTERRUPT`（故障注入）、`MOCK_WEATHER`（天气模拟）
