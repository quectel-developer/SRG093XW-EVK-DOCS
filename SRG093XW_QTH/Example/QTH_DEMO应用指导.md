# SRG093XW QTH DEMO 应用指导

> 适用固件包：`SRG093XWR01A01_OCPU_QTH_BEAT202612211402`
> 入口文件：`main_demo.c`　编译命令：`sh build_demo.sh`
> 配套文档：《SRG093XW_QTH云固件应用指导》（产品注册、参数获取、编译环境、下发通道说明见该文档）
> 文中 `<ROOT>` 为交付目录在板端的实际路径

---

## 功能说明

DEMO 不接入真实传感器，数据仅用于验证上下行链路。

| 功能 | 内容 | 周期 |
| --- | --- | --- |
| 上行物模型数据 | `switch(bool)` / `bright(int)` / `temp(float)`，温度每次 +0.1 | 5 s |
| 上行透传数据 | 文本 `FAKE sw=0 bright=50 temp=26.0` | 10 s |
| 下行透传命令 | 解析命令修改内部状态，回传 `ACK:...` | 实时 |
| 下行物模型指令 | 收到 `QTH_DPCMD_TSL_WRITE` 后按数据点 ID 更新状态并回报 | 实时 |

## 编译与运行

命令在板端串口终端执行。前提：板子已完成 Wi-Fi 连接，`ip link` 中可见 `mlan0`。

DEMO 源码与脚本位于独立目录 `Example/`，与固件包分开存放。首次使用先将两个文件复制到固件包根目录，再编译运行。`<ROOT>` 为目录在板端的路径：

```sh
cp <ROOT>/Example/main_demo.c <ROOT>/Example/build_demo.sh <ROOT>/SRG093XWR01A01_OCPU_QTH/
cd <ROOT>/SRG093XWR01A01_OCPU_QTH
sh build_demo.sh
killall qth_linux.bin
nohup stdbuf -oL -eL ./.output/qth_linux.bin > /root/qth_trial.log 2>&1 &
tail -f /root/qth_trial.log
```

**运行前必须先停止已在运行的实例**（`killall qth_linux.bin`）。同名二进制只允许一个进程，若云固件或其他实例仍在运行，新进程会因同一 DeviceKey 二次登录被平台拒绝，日志表现为反复出现 `dev event:2 result:-17921`。

`build_demo.sh` 为独立编译脚本，内部通过 `make -f -` 复用 `makefile.mk` 中的源文件列表、头文件目录与编译参数，不改动包内 `makefile`（`AT` / `OPEN` 目标保持原样）。

编译产物为 `.output/qth_linux.bin`，与云固件（`make OPEN`）同名。运行过 DEMO 后切回云固件：

```sh
make OPEN
killall qth_linux.bin
nohup stdbuf -oL -eL ./.output/qth_linux.bin > /root/qth_open.log 2>&1 &
```

`make OPEN` 仅重新链接（目标文件已存在），无需 `make clean`。也可在切换前备份二进制（`cp .output/qth_linux.bin /root/qth_demo.bin`），之后直接运行备份文件。

## 参数配置

`main_demo.c` 顶部宏，取值方式见《SRG093XW_QTH云固件应用指导》「参数清单与填写位置」：

```c
#define DEMO_PK "<PK>"               /* 平台产品 PK */
#define DEMO_PS "<PS>"               /* 平台产品 PS */
#define DEMO_DP_SWITCH 1             /* 物模型数据点 ID，与平台一致 */
#define DEMO_DP_BRIGHT 2
#define DEMO_DP_TEMP   3
```

上报周期位于 `demo_main()`：`tick % 5` 控制物模型上报，`tick % 10` 控制透传上报。修改宏后需重新执行 `sh build_demo.sh` 并重启进程。

## 下行命令表

控制台「设备调试」页以 Text 模式发送：

| 下发内容 | 板端动作 | 回传内容 |
| --- | --- | --- |
| `on` | 开关置 1 | `ACK:switch=on` |
| `off` | 开关置 0 | `ACK:switch=off` |
| `bright=80` | 亮度置 80，限幅 0–100 | `ACK:bright=80` |
| 其他任意文本（如 `hello`） | 不修改状态 | `ACK:hello` |

## 控制台操作步骤

1. 在设备列表中确认 `qdp<PK><DEVICE_KEY>` 处于在线状态。
2. 进入「设备调试」页，数据格式选择 Text。
3. 依次发送 `on`、`bright=80`、`off`、`hello`，每条间隔 2 s。
4. 在「上行数据」区域查看回传的 `ACK:...`，以及每 10 s 一条 `FAKE sw=… bright=… temp=…`。
5. 发送 `on` 后 `FAKE` 中 `sw` 变为 1，发送 `bright=80` 后 `bright` 变为 80，表示命令已生效。

## 运行现象

启动后由 `main_demo.c` 创建 `qth_demo` 线程，初始化与连云流程与云固件一致，差异在连云之后的行为：

控制台侧现象：

| 位置 | 现象 |
| --- | --- |
| 设备列表 | `qdp<PK><DEVICE_KEY>` 显示在线 |
| 属性面板 | 每 5 s 刷新一次，温度持续递增 |
| 设备调试 - 上行数据 | 每 10 s 一条 `FAKE sw=… bright=… temp=…`，收到命令后追加一条 `ACK:…` |
| 设备调试 - 下发透传 | 1 s 内收到对应 `ACK:…`，`FAKE` 中的 `sw`、`bright` 随命令变化 |
| 在线调试 - 属性设置 | 下发后板端立即补报一次当前值 |

## 日志关键字

| 日志片段 | 含义 |
| --- | --- |
| `dev event:0 result:0` | 设备初始化完成 |
| `wifi connect router success` | Wi-Fi 连接成功 |
| `dev event:2 result:0` | 连云（DMP）成功 |
| `report tsl ret:<pkgId> switch:0 bright:50 temp:25.9` | 上行物模型假数据，返回值为 pkgId，递增即发送成功 |
| `send raw ret:<pkgId> payload:FAKE ...` | 上行透传假数据 |
| `recv trans[0005]` + hexdump | 收到云端透传下行，显示长度与原始字节 |
| `downlink trans cmd:[hello] -> ACK:hello` | 命令解析结果 |
| `send raw ret:<pkgId> payload:ACK:hello` | 回传 ACK |
| `fire MQTT ping to=120000 rep=3` | MQTT 心跳 |

## 运行记录

```
08:00:07.043  wifi connect router success
08:00:09.823  dev event:2 result:0
08:00:25.147  report tsl ret:44681 switch:0 bright:50 temp:25.90
08:02:02.589  recv trans[0002] → cmd:[on]        → ACK:switch=on
08:02:30.486  recv trans[0009] → cmd:[bright=80] → ACK:bright=80
08:02:40.166  send raw FAKE sw=1 bright=80 temp=28.8
08:02:41.498  recv trans[0003] → cmd:[off]       → ACK:switch=off
08:02:50.167  send raw FAKE sw=0 bright=80 temp=29.1
08:03:52.905  recv trans[0005] 68 65 6C 6C 6F  → ACK:hello
```

## 故障排查

| 现象 | 原因 | 处理方式 |
| --- | --- | --- |
| 反复出现 `dev event:2 result:-17921` | 已有实例在运行，同一 DeviceKey 二次登录 | `killall qth_linux.bin` 后重新启动 |
| `wifi connect timeout`，`dev event:1 result:-7170/-7169` | 热点未开启、不在 2.4 GHz 范围或密码错误 | 开启热点并重新配网，确认 `ip link` 中有 `mlan0` 且已获取 IP |
| 连云成功但控制台离线 | `DEMO_PK` 与控制台设备所属产品不一致 | 核对 PK 与设备名，见《SRG093XW_QTH云固件应用指导》「板端在线、控制台离线」 |
| 下行无响应 | 产品无物模型、按 Hex 发送、或发到其他设备 | 使用 Text 模式透传命令，参考《SRG093XW_QTH云固件应用指导》「云端下行收不到」 |
| 日志输出不实时 | stdout 块缓冲 | 使用 `stdbuf -oL` 启动 |
