# 智能照明与节能控制系统（Qt 课程设计）

基于 Qt Widgets 的实训楼照明管理程序：分区与灯具台账、光照/定时/延时策略、手动与区域批量控制、
能耗与节能率统计、故障告警与操作日志。设备侧由本地 TCP 模拟灯具节点承担，界面数值全部来自节点上报。

## 1. 开发与运行环境

| 项目 | 说明 |
| --- | --- |
| 操作系统 | Windows 10 64 位（Windows 11 亦可） |
| Qt 版本 | Qt 5.12.11（Widgets、Sql、Network、Gui） |
| 编译器 | MinGW 7.3 64-bit |
| C++ 标准 | C++11（`CONFIG += c++11`） |
| 第三方库 | 无；图表用 QPainter 自绘，数据库为 Qt 自带 QSQLITE 驱动 |
| 构建方式 | qmake 工程（`SmartLighting.pro`），无 CMake |

## 2. 构建步骤

命令行方式（在 Qt 自带的 MinGW 环境变量下执行）：

```bash
qmake SmartLighting.pro -spec win32-g++
mingw32-make -f Makefile.Release -j4
```

也可以在 Qt Creator 中打开 `SmartLighting.pro`，选择 Qt 5.12.11 MinGW 64-bit 套件后直接构建。
Release 产物为 `release/SmartLighting.exe`。

## 3. 运行方式

1. 把 `SmartLighting.exe` 与 Qt 运行库（Qt5Core/Gui/Widgets/Sql、platforms、sqldrivers、MinGW 运行库）放在同一目录；
2. 首次运行会在 exe 同级的 `data/` 下自动创建 `lighting.db` 并写入演示数据；
3. 默认账号：`admin / 123456`（管理员）、`operator / 123456`（操作员，无用户管理权限）。

可选启动参数：

| 参数 / 变量 | 作用 |
| --- | --- |
| `--capture` | 自动遍历各页面并截图，用于报告配图 |
| `--out <目录>` | 配合 `--capture` 指定截图输出目录 |
| `SMARTLIGHT_DEMO=1` | 演示模式：光照与人员状态取固定值，关闭随机故障 |
| `SMARTLIGHT_NODE_PORT=<端口>` | 修改模拟节点监听端口，默认 17603 |

## 4. 设备通信链路

程序启动后，进程内启动 `LampNodeServer`（QTcpServer）监听 `127.0.0.1:17603`，等效于一块挂载 29 盏灯的灯控板；
`LampClient`（QTcpSocket）作为客户端连接该节点。报文为 **UTF-8 的 JSON 行帧**（一行一帧，以换行分隔）。

| 方向 | 类型 | 说明 |
| --- | --- | --- |
| 设备 → Qt | `hello` | 连接建立后上报节点标识、固件版本与挂载灯具，完成设备识别 |
| 设备 → Qt | `telemetry` | 每区域每秒一条：光照度 `lux`、人体感应 `occ` |
| 设备 → Qt | `state` | 每秒一条全量灯具状态：`id/zone/online/on/bri/dimmable` |
| 设备 → Qt | `ack` | 命令应答：`seq` 配对、`result` 为 ok/err、`code` 为结果码 |
| 设备 → Qt | `event` | 故障/恢复事件，携带级别与说明 |
| 设备 → Qt | `pong` | 心跳应答 |
| Qt → 设备 | `welcome` | 握手应答，完成连接建立 |
| Qt → 设备 | `cmd` | `action` 为 set/sync/repair/inject_fault/reboot/query |
| Qt → 设备 | `ping` | 心跳请求，每 5 秒一次 |

异常处理：命令带 30–90 ms 处理时延后异步应答，3 秒未收到 `ack` 记为超时并重试下一轮；
离线灯具拒绝控制并返回 `OFFLINE`；心跳 15 秒无数据判定断链，客户端按 2/4/6 秒退避重连；
接收端按行缓存半包，解析失败的帧只记录不中断链路。

报文示例：

```json
{"type":"telemetry","node":"NODE-LGT-01","zone":1,"lux":164.5,"occ":1,"ts":"12:06:06"}
{"type":"ack","seq":"9001","id":1,"result":"ok","code":"STATE","on":1,"bri":71,"online":1}
{"action":"set","bri":20,"id":21,"seq":"22","source":"auto","type":"cmd"}
```

界面中的“通信链路”页面实时记录全部收发帧，可直接用于现场验证命令应答与断线重连。

## 5. 目录结构

```
SmartLighting.pro        工程文件（qmake）
main.cpp                 入口：打开数据库 → 登录 → 主窗口
core/                    数据库单例与建表种子、控制引擎（策略/能耗/状态同步）
net/                     通信协议、模拟灯具节点服务端、Qt 端节点客户端
ui/                      8 个页面、Model/View 模型、自绘平面图与图表
docs/                    运行截图、报告配图与课程设计报告
```

## 6. 数据库

SQLite 单文件，7 张表：`users`、`zones`、`lamps`、`policies`、`energy_daily`、`alarms`、`logs`。
密码以固定前缀盐 `smartlight:` + SHA-256 摘要存储；打开数据库时启用外键约束。