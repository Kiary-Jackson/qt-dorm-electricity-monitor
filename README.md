# 智慧宿舍用电监测与安全提醒系统（DormPowerMonitor）

《Qt应用程序开发》课程设计项目（2026 秋季学期，题库第 8 题，智能家居与环境物联网方向）。

Qt 6 Widgets 桌面端作为核心，独立进程模拟器 `ElectricSim` 通过 TCP + NDJSON 上报 12 个宿舍房间节点的电压、电流、功率、电能、温度与功率因数；系统提供实时监测、阈值与规则告警、告警确认与恢复、Qt Charts 趋势与分时统计、历史查询与 CSV 导出、远程命令应答、房间用电排行和规则配置持久化，共 8 个功能页面。

## 目录结构

- `DormPowerMonitor/`：完整 Qt 工程（主程序 `app/`、公共协议 `common/`、独立模拟器 `simulator/`、文档 `docs/`），构建与运行方式见 [DormPowerMonitor/README.md](DormPowerMonitor/README.md)。
- `实验截图/`：15 张真实运行截图（编号 00–14），覆盖注册在线、实时曲线、告警与恢复、离线、协议异常、命令成功/超时、分时统计、CSV 导出和排行。
- `报告图表/`：报告用系统总体架构与数据流图、开发计划甘特图。
- `2024414290307-冯凯源-智慧宿舍用电监测与安全提醒系统-课程设计报告.docx`：课程设计报告。
- `选题审核说明_智慧宿舍用电监测与安全提醒系统.docx`：选题审核说明。

## 快速运行

1. 启动主程序 `DormPowerMonitor.exe`（默认监听 `127.0.0.1:15080`）。
2. 启动模拟器：`ElectricSim.exe --host 127.0.0.1 --port 15080 --gateway sim-1 --building 1 --floors 3 --rooms 4 --interval 1`。
3. 模拟器控制台输入 `help` 查看 `over`、`offline`、`dup`、`badjson`、`badmsg`、`noack`、`cut`、`status` 等命令。

## 主要文档

- 通信协议与模拟器操作：`DormPowerMonitor/docs/PROTOCOL.md`
- 测试用例（T01–T13）：`DormPowerMonitor/docs/TEST_CASES.md`
- 工程说明与构建命令：`DormPowerMonitor/README.md`
- 在线仓库：https://github.com/Kiary-Jackson/qt-dorm-electricity-monitor

## 版本管理

项目使用 Git 管理开发过程，源代码压缩包保留 `.git/` 目录，解压后可直接执行 `git log --oneline` 查看完整提交历史。