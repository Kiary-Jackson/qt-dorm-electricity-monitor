# 智慧宿舍用电监测与安全提醒系统（DormPowerMonitor）

《Qt应用程序开发》课程设计工程（2026 秋季学期，题库第 8 题，智能家居与环境物联网方向）。

主程序为 Qt 6 Widgets 桌面端，模拟器 `ElectricSim` 为**独立进程**，两者通过 TCP + NDJSON 通信。
当前已完成选题说明中规划的全部必做功能与拓展功能：实时监测、阈值/规则告警、事件确认、
趋势与分时统计、历史查询与 CSV 导出、远程命令与应答、房间排行、峰平谷分时电费、规则配置持久化。

## 目录结构

```
DormPowerMonitor/
├─ DormPowerMonitor.pro       qmake 子工程入口（app + simulator）
├─ common/                    主程序与模拟器共用的协议模块
│  ├─ protocol.h/.cpp         常量、消息构造、NDJSON 编解码与字段校验
│  ├─ tariff.h                峰/平/谷分时电价模型与校验
│  └─ common.pri
├─ app/                       Qt Widgets 桌面端
│  ├─ main.cpp
│  ├─ core/                   业务与通信层
│  │  ├─ networkworker.*      QThread 中的 TCP 监听、按行拆包、注册/心跳状态、命令发送
│  │  ├─ appcontroller.*      协调网络线程、模型、告警引擎、数据库、命令超时重试、规则读写
│  │  ├─ alarmengine.*        过功率、过温、违规大功率电器（持续 N 秒）规则与恢复
│  │  └─ database.*           SQLite 五表读写、历史/分时/排行查询、CSV 导出
│  ├─ model/                  Model/View 数据模型
│  │  ├─ roomtablemodel.*     房间实时状态表模型（去重、越限标记、在线状态）
│  │  ├─ alarmtablemodel.*    告警列表模型（确认/恢复/关闭）
│  │  ├─ commlogmodel.*       通信日志环形缓冲模型（最近 1000 条）
│  │  └─ telemetrytablemodel.* 历史遥测查询结果表模型
│  └─ ui/                     界面层
│     ├─ mainwindow.*         左侧导航 + QStackedWidget + 状态栏
│     ├─ pages.*              总览看板、实时监测、房间详情页面
│     ├─ charts.*             TelemetryChart 实时/历史曲线控件（Qt Charts）
│     ├─ historypage.*        历史查询、趋势曲线、分时柱状图、分时电费、CSV 导出
│     ├─ rankingpage.*        房间用电排行（Top10 横向柱状图 + 明细表）
│     └─ settingspage.*       默认告警规则与峰平谷分时电价配置
├─ simulator/                 独立设备模拟器 ElectricSim（控制台程序）
│  ├─ main.cpp                命令行参数与标准输入线程
│  └─ simgateway.*            节点物理量模拟、上报、命令应答、故障/场景注入
└─ docs/
   ├─ PROTOCOL.md             通信协议与模拟器操作说明
   └─ TEST_CASES.md           测试用例与执行记录（T01–T13）
```

## 开发环境

- Qt 6.11.2 MinGW 64-bit（含 Qt Charts、Qt SQL 及 SQLite 驱动），本机路径 `D:\Qt\6.11.2\mingw_64`
- 编译器：MinGW 13.1（`D:\Qt\Tools\mingw1310_64`）
- 构建方式：Qt Creator 打开 `DormPowerMonitor.pro`，或命令行 qmake

## 命令行构建

```powershell
$env:PATH = "D:\Qt\6.11.2\mingw_64\bin;D:\Qt\Tools\mingw1310_64\bin;" + $env:PATH
cd DormPowerMonitor
mkdir build; cd build
qmake ../DormPowerMonitor.pro CONFIG+=release
mingw32-make -j8
```

生成文件：

- `build/app/release/DormPowerMonitor.exe`（主程序）
- `build/simulator/release/ElectricSim.exe`（模拟器）

直接双击或在未配置 Qt 环境的机器上运行需要先用 `windeployqt` 收集依赖。

## 运行

1. 启动主程序 `DormPowerMonitor.exe`。程序在自身目录创建 `electric_monitor.db`，并在 `127.0.0.1:15080` 监听模拟器连接。
2. 启动模拟器（可以多开，每个实例代表一栋楼的网关）：

```powershell
ElectricSim.exe --gateway sim-1 --building 1 --floors 3 --rooms 4 --interval 1
ElectricSim.exe --gateway sim-2 --building 2 --floors 3 --rooms 4 --interval 1
```

3. 在模拟器控制台输入 `help` 查看注入命令，例如 `over 1-101 1500 30`、`offline 1-102 30`、`dup 1-103`、`badjson`、`badmsg`、`noack on`、`cut 10`、`status`、`quit`。

## 已实现功能

- **通信链路**：`QTcpServer/QTcpSocket` 位于独立 `QThread`，NDJSON 按行拆包；支持 register / heartbeat / telemetry / event / command / ack；未知设备、非法 JSON、缺字段、越界数值、重复 seq 均被拒收或去重并写入通信日志。
- **在线状态**：心跳 5 s、超过 15 s 无报文判定离线并产生“设备离线”告警，恢复上报自动恢复在线并标记告警已恢复；网关断线时其名下节点全部离线。
- **告警规则**：过功率（带滞回）、过温、违规大功率电器（持续 5 s），同类告警恢复前只产生一条；告警可确认、关闭并记入 SQLite；房间级阈值可在“房间详情”单独设置。
- **命令下发**：合闸/拉闸、读取状态、设置上报周期；按 seq 匹配 ack，3 s 超时重试一次，仍失败记为“超时失败”，全过程写入 `command_log`。
- **数据持久化**：room、telemetry、alarm、command_log、app_setting 五张表；遥测历史可导出带 BOM 的 UTF-8 CSV。
- **界面（8 页）**：总览看板（指标卡 + 当日总功率实时曲线）、实时监测（楼栋筛选、仅看异常、双击进详情）、房间详情（数值、阈值、三条实时曲线、命令按钮与状态反馈）、告警中心（确认/关闭）、历史与统计（条件查询、趋势曲线、分时柱状图、峰平谷电费表、明细表、CSV 导出）、房间排行（今日电量 Top10 柱状图与明细表、楼栋筛选、双击进详情）、通信日志、规则配置（告警规则与分时电价持久化）。
- **峰平谷分时电价**：峰/谷各一段小时区间（可跨零点），其余为平段；可配置三段电价并持久化到 `app_setting`，历史统计按小时归档估算电费。
- **模拟器**：默认 24 个节点（2 栋楼各 12 间，每实例 1 栋）；电压、电流、功率、功率因数、电能、温度满足物理关系；支持大功率注入（同时带温度上升）、离线、重复报文、非法报文、不回应答、断线重连等场景。

## 测试

测试用例与建议执行顺序见 `docs/TEST_CASES.md`（T01–T13，覆盖正常流程、告警、异常报文、命令超时、断线重连、持久化等）。