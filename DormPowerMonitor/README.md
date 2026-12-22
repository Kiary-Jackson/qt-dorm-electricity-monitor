# 智慧宿舍用电监测与安全提醒系统（DormPowerMonitor）

《Qt应用程序开发》课程设计工程（2026 秋季学期，题库第 8 题，智能家居与环境物联网方向）。

当前为**工程骨架阶段**：Qt 6 Widgets 主程序与独立模拟器已经可以通过 TCP 跑通
“模拟器注册 → 周期上报遥测与心跳 → Qt 端解析入库 → 阈值/规则告警 → 告警记录”
的端到端最小闭环，界面提供了完整的页面导航与基础交互，Qt Charts 曲线、历史统计等留待后续迭代填充。

## 目录结构

```
DormPowerMonitor/
├─ DormPowerMonitor.pro       qmake 子工程入口（app + simulator）
├─ common/                    主程序与模拟器共用的协议模块
│  ├─ protocol.h/.cpp         常量、消息构造、NDJSON 编解码与字段校验
│  └─ common.pri
├─ app/                       Qt Widgets 桌面端
│  ├─ main.cpp
│  ├─ core/                   业务与通信层
│  │  ├─ networkworker.*      QThread 中的 TCP 监听、按行拆包、注册/心跳状态、命令发送
│  │  ├─ appcontroller.*      协调网络线程、模型、告警引擎、数据库、命令超时重试
│  │  ├─ alarmengine.*        过功率、过温、违规大功率电器（持续 N 秒）规则与恢复
│  │  └─ database.*           SQLite 建表与读写、CSV 导出
│  ├─ model/                  Model/View 数据模型
│  │  ├─ roomtablemodel.*     房间实时状态表模型（去重、越限标记、在线状态）
│  │  ├─ alarmtablemodel.*    告警列表模型（确认/恢复/关闭）
│  │  └─ commlogmodel.*       通信日志环形缓冲模型（最近 1000 条）
│  └─ ui/                     界面层
│     ├─ mainwindow.*         左侧导航 + QStackedWidget + 状态栏
│     └─ pages.*              总览看板、实时监测、房间详情页面
├─ simulator/                 独立设备模拟器 ElectricSim（控制台程序）
│  ├─ main.cpp                命令行参数与标准输入线程
│  └─ simgateway.*            节点物理量模拟、上报、命令应答、故障/场景注入
└─ docs/PROTOCOL.md           通信协议与模拟器操作说明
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

直接双击或在未配置 Qt 环境的机器上运行需要先用 `windeployqt` 收集依赖（后续迭代完成并做启动验证）。

## 运行

1. 启动主程序 `DormPowerMonitor.exe`。程序在自身目录创建 `electric_monitor.db`，并在 `127.0.0.1:15080` 监听模拟器连接。
2. 启动模拟器（可以多开，每个实例代表一栋楼的网关）：

```powershell
ElectricSim.exe --gateway GW-1 --building 1 --floors 3 --rooms 4 --interval 5
ElectricSim.exe --gateway GW-2 --building 2 --floors 3 --rooms 4 --interval 5
```

3. 在模拟器控制台输入 `help` 查看注入命令，例如 `over 1-101 1300 20`、`offline 1-102 20`、`dup 1-101`、`badjson`、`noack on`、`cut 10`。

## 骨架阶段已实现

- **通信链路**：`QTcpServer/QTcpSocket` 位于独立 `QThread`，NDJSON 按行拆包；支持 register / heartbeat / telemetry / event / command / ack；未知设备、非法 JSON、缺字段、越界数值、重复 seq 均被拒收或去重并写入通信日志。
- **在线状态**：心跳 5 s、超过 15 s 无报文判定离线并产生“设备离线”告警，恢复上报自动恢复在线并标记告警已恢复；网关断线时其名下节点全部离线。
- **告警规则**：过功率（带滞回）、过温、违规大功率电器（持续 5 s），同类告警恢复前只产生一条；告警可确认、关闭并记入 SQLite。
- **命令下发**：合闸/拉闸、读取状态、设置上报周期；按 seq 匹配 ack，3 s 超时重试一次，仍失败记为“超时失败”，全过程写入 `command_log`。
- **数据持久化**：room、telemetry、alarm、command_log、app_setting 五张表；遥测历史可导出带 BOM 的 UTF-8 CSV。
- **界面**：总览看板指标卡、实时监测表（楼栋筛选、仅看异常、双击进详情）、房间详情（数值、阈值、命令按钮与状态反馈）、告警中心、历史与统计（导出入口）、通信日志、规则配置说明页。
- **模拟器**：24 个节点（2 栋楼各 12 间）；电压、电流、功率、功率因数、电能、温度满足物理关系；支持大功率注入、离线、重复报文、非法报文、不回应答、断线重连等场景。

## 后续迭代

- 接入 Qt Charts：总览/房间详情的实时曲线、历史趋势与分时柱状图。
- 历史与统计页面：按房间和时间查询、分页、聚合统计。
- 规则配置页面：写入 `app_setting` 并热更新默认阈值与持续时长。
- 告警合并次数显示、界面细节与样式统一。
- Release 打包（windeployqt）、测试用例记录、报告与演示视频。