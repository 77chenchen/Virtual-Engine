#  Virtual Engine Performance Monitoring System (EICAS Simulator)

> A Qt-based virtual aircraft engine performance monitoring and fault simulation system  
> 基于 Qt 的虚拟航空发动机性能监控与异常仿真系统

---

##  Project Overview | 项目简介

This project implements a **virtual aircraft engine performance monitoring module**, inspired by real-world **EICAS (Engine Indication and Crew Alerting System)** used in modern aircraft.

The system simulates engine behavior, displays key parameters in real time, and supports **fault injection, abnormal detection, and warning generation**, following simplified aviation logic and safety rules.

本项目实现了一个 **虚拟发动机性能监控系统**，参考真实飞机上的 **EICAS（发动机指示与机组警告系统）**，  
能够对发动机运行过程进行仿真、显示关键参数，并支持 **多种故障场景注入与异常告警**。

---

##  Features | 功能特性

### Engine Simulation | 发动机仿真
- Three operating phases:
  - **Start-up**
  - **Steady operation**
  - **Shutdown**
- Logarithmic / linear dynamics for:
  - Engine speed (N)
  - Exhaust Gas Temperature (EGT)
  - Fuel flow (V)
  - Fuel remaining (C)

### Real-Time Display | 实时数据显示
- Digital indicators
- Circular gauge dials (0°–210°)
- Unified physical value clamping for realism and safety

### Fault Injection & Detection | 故障注入与检测
- **14 independent fault scenarios**, selectable via checkboxes:
  - Sensor failures (N / EGT / Fuel)
  - Overspeed (N1 > 105%, >120%)
  - Overtemperature (Start / Steady phase)
  - Low fuel & fuel flow overflow
- Multi-level warning system:
  - 🟢 Normal
  - 🟠 Amber (Caution)
  - 🔴 Red (Warning / Engine shutdown)

###  Logging | 日志系统
- Real-time status and warning logs
- Warning de-duplication within 5 seconds
- Ready for CSV / log file export

---

##  UI Preview | 界面示意

- Engine speed & EGT gauges
- START / STOP control buttons
- Thrust increase / decrease
- Fault scenario control panel
- Status & warning message console

*(UI implemented using Qt Widgets)*

---

## Tech Stack | 技术栈

- **Language:** C++17  
- **GUI Framework:** Qt 6 (Qt Widgets)  
- **Build System:** CMake  


