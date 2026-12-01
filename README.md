# consumer-robot-arch

**消费级家用机器人终端架构通用设计**（Universal On-board Architecture for Consumer Robots）

面向扫地机器人、无边界割草机器人、智能泳池清洁机器人等消费级家用机器人品类，沉淀一套**边界清晰、跨品类同源复用、Simulation-First（原生可仿真）且支持秒级确定性回放**的终端整机通用架构设计与工程参考实现。

## 终端四层软件架构全景

| 层级 | 模块定位 | 核心职责 |
| :--- | :--- | :--- |
| **L4 端侧整机中台层** (`middle-platform`) | 状态大脑与事件中枢 | 多源事件归一化、全局唯一权威状态（SSOT）、混合决策编排（HFSM + BT）、统一安全仲裁、确定性录制回放与三级 SIL 仿真 |
| **L3 核心算法层** (`algorithm`) | 空间认知与运动规划 | 定位建图（SLAM / RTK-VIO / 水下航位推算）、AI 感知避障、全局覆盖与局部规划控制（PnC） |
| **L2 系统软件层** (`system-bsp`) | OS 底座与连接管道 | Linux 裁剪与启动、设备树与驱动、Wi-Fi / 4G / BLE 管理、ESP 协处理器通信、MQTT / IoT 传输通道、底层 OTA 刷写 |
| **L1 电控固件层** (`mcu-firmware`) | 硬实时执行与保护 | FreeRTOS / 裸机控制、轮毂 / 风机 / 刀盘 / 水泵实时 PID、底层传感器高频采样、BMS 与硬件级急停 |

## 架构文档索引（`doc/`）

- [消费级家用机器人“端侧整机中台层”架构设计深度调研报告](doc/middle-platform-architecture-report.md)：涵盖架构边界界定、第一性原则理想架构模型与伪代码、四大主流工业流派与厂商实践对比、五层六边形量产标杆架构及前沿演进方向。
