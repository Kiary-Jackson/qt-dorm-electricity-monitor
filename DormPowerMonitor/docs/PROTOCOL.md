# 通信协议与模拟器操作说明

## 1. 传输方式

- 主程序 Qt 端 `QTcpServer` 监听 `127.0.0.1:15080`（本地回环，仅用于课程演示）。
- 模拟器作为 TCP 客户端连接；一个模拟器实例代表一栋楼的网关，管理其下多个房间节点。
- 编码为按行分隔的 JSON（NDJSON）：每条消息一行、UTF-8、以 `\n` 结束。接收端按行拆包，半包留在缓冲区等待后续字节。
- 单行最大 64 KB，超长视为异常并丢弃该缓冲区。

## 2. 公共字段

所有消息顶层包含：

| 字段 | 类型 | 说明 |
|---|---|---|
| msg_type | string | register / heartbeat / telemetry / event / command / ack |
| device_id | string | 房间节点标识，如 `1-101`；register 消息使用 `gateway_id` |
| timestamp | number | 毫秒时间戳，必须大于 0 |
| seq | number | 非负整数；遥测与心跳按设备单调递增，命令与应答使用同一个 seq 配对 |
| payload | object | 业务字段（register / telemetry / event / ack 的 status、err） |

## 3. 消息类型

### register（模拟器 → Qt）

连接建立后立即发送一次，登记该网关下属的房间节点。

```json
{"msg_type":"register","gateway_id":"GW-1","timestamp":1797840000000,"seq":1,
 "payload":{"rooms":["1-101","1-102","1-103","1-104","1-201"]}}
```

Qt 端校验 rooms 非空后登记设备，回复 `ack`（device_id 为 gateway_id，seq 相同）。未注册的 device_id 发来的其他消息按“未知设备”拒收。

### heartbeat（模拟器 → Qt）

每 5 秒一次，无 payload。Qt 端刷新 lastSeen；超过 15 秒未收到该设备任何报文则判定离线并产生“设备离线”告警。

```json
{"msg_type":"heartbeat","device_id":"1-101","timestamp":1797840125000,"seq":1043}
```

### telemetry（模拟器 → Qt）

每 5 秒一次（可由 SET_INTERVAL 命令调整为 1–60 秒）。

```json
{"msg_type":"telemetry","device_id":"1-101","timestamp":1797840123456,"seq":1042,
 "payload":{"voltage":220.4,"current":1.86,"power":394.2,"energy_kwh":18.632,
            "temperature":31.5,"power_factor":0.96}}
```

payload 字段校验规则（不满足则整条拒收并记录协议异常）：

| 字段 | 含义 | 合法范围 |
|---|---|---|
| voltage | 电压 (V) | (0, 300] |
| current | 电流 (A) | [0, 100] |
| power | 有功功率 (W) | [0, 20000] |
| energy_kwh | 累计电能 (kWh) | [0, 1e9] |
| temperature | 线路温度 (℃) | [-20, 150] |
| power_factor | 功率因数 | (0, 1] |

同一 device_id 且 seq 不大于已处理值的遥测视为重复报文，丢弃不入库。

### event（模拟器 → Qt）

节点主动上报的本地事件，payload：`event` 事件码、`value` 数值。Qt 端记录为“设备事件:事件码”提示类告警。

```json
{"msg_type":"event","device_id":"1-101","timestamp":1797840125000,"seq":1050,
 "payload":{"event":"OVER_TEMP","value":72.5}}
```

### command（Qt → 模拟器）

```json
{"msg_type":"command","device_id":"1-101","timestamp":1797840130000,"seq":501,
 "command":"SET_SWITCH","params":{"state":1}}
```

| command | params | 说明 |
|---|---|---|
| SET_SWITCH | `{"state": 1/0}` | 模拟合闸 / 拉闸 |
| READ_STATUS | 无 | 读取当前状态 |
| SET_INTERVAL | `{"interval": 1..60}` | 修改该模拟器实例的上报周期（秒） |

### ack（模拟器 → Qt）

```json
{"msg_type":"ack","device_id":"1-101","timestamp":1797840130120,"seq":501,"status":"ok","err":""}
```

- `seq` 与请求一致；`status` 为 `ok` 或 `failed`；`err` 为错误码：`unknown_device`、`unknown_command`、`invalid_params`、`device_offline` 等。
- Qt 端 3 秒内未收到应答会重发同一 seq 的命令一次；再次超时记为“超时失败”。全部发送与应答写入 `command_log`。

## 4. 异常处理约定

| 场景 | Qt 端处理 |
|---|---|
| 非法 JSON、缺少必填字段、payload 非对象、字段非数值或越界 | 整条拒收，写入通信日志（标红）并记录协议异常原因，不影响同一连接的其他消息 |
| 未注册的 device_id | 拒收，记录“未知设备” |
| 重复 / 旧 seq 遥测 | 丢弃，不更新界面也不入库 |
| 迟到或不匹配的 ack | 忽略（找不到待应答命令） |
| 命令超时 | 重试 1 次，仍失败标记“超时失败” |
| 心跳超时（>15 s） | 节点置离线并产生“设备离线”告警，恢复上报后告警自动变为“已恢复” |
| TCP 断线 | 该网关名下节点全部置离线并产生离线告警，模拟器重连注册后恢复 |

## 5. 模拟器 ElectricSim 使用

```
ElectricSim.exe [--host 127.0.0.1] [--port 15080] [--gateway GW-1]
                [--building 1] [--floors 3] [--rooms 4]
                [--interval 5] [--seed 20261222]
```

默认生成 3 层 × 每层 4 间 = 12 个节点，设备标识形如 `1-101`、`1-304`。多开两个实例（`--building 1 --gateway GW-1` 与 `--building 2 --gateway GW-2`）即模拟 2 栋楼共 24 个节点。

启动后在控制台输入命令：

| 命令 | 作用 |
|---|---|
| `help` | 查看帮助 |
| `status` | 打印各节点功率、温度、电能、开关与离线注入状态 |
| `over 1-101 1300 20` | 向指定房间叠加 1300 W 大功率负荷，持续 20 秒后自动移除 |
| `offline 1-102 20` | 指定节点停止上报 20 秒（用于心跳超时与恢复测试） |
| `dup 1-101` | 重复发送该节点上一条遥测 2 次（用于去重测试） |
| `badjson` | 发送截断的非法 JSON（用于非法报文测试） |
| `badmsg` | 发送缺少 device_id 的报文（用于缺字段测试） |
| `noack on` / `noack off` | 开启/关闭“不回复命令应答”（用于命令超时重试测试） |
| `cut 10` | 主动断开连接并在 10 秒后重连（用于断线重连测试） |
| `quit` | 退出模拟器 |

数据规则：基础负荷 180–350 W 随机波动；电压 220±2 V；功率因数 0.93–0.97（叠加负荷时 0.84–0.88）；
电流按 I = P / (U × cosφ) 计算；电能按功率积分累加；线路温度以 28 ℃ 为基准随负载按一阶惯性上升。
随机种子固定时数据可复现。