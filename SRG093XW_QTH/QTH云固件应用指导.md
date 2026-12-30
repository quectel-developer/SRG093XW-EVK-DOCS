# SRG093XW 云固件（QTH SDK）应用指导

---

# 固件包介绍

## 功能概述

固件运行于 SRG093X-W 模组 Linux 侧，负责设备接入移远云（IoT 平台）。

处理流程：

```
上电 → 连接路由器 → MQTT over TLS 连云 → 订阅下行主题
     → 上报物模型/透传数据 → 接收云端属性下发与透传命令 → 执行动作
```

设备首次上电且未配网时进入 BLE 配网，广播名格式为 `QUEC_BLE_xxxx`，通过移远配网 App 写入 Wi-Fi 账号密码。

## 编译入口

| 入口文件 | 编译命令 | 功能 | 状态 |
| --- | --- | --- | --- |
| `main_oc.c` + `qth_app/Ql_iotMain.c` | `make OPEN` | 完整业务应用：BLE 配网、连云、物模型、期望值、影子、OTA、透传 | 可编译可运行 |
| `main_demo.c` | `sh build_demo.sh` | 试用示例：假数据上行 + 云端命令响应（见「DEMO 使用」） | 可编译可运行 |
| `main_at.c` | `make AT` | AT 指令服务（本地 socket 39999） | 无法编译，缺 `qhal_atcmd.h`（见「make AT 编译失败」） |

产物统一为 `.output/qth_linux.bin`。

## 目录结构

```
SRG093XW_QTH/
├── QTH云固件应用指导.md          # 本文档
├── Example/                      # DEMO 相关文件，与固件包分开存放
│   ├── QTH_DEMO应用指导.md       # DEMO 使用说明
│   ├── main_demo.c               # DEMO 模式入口
│   └── build_demo.sh             # DEMO 独立编译脚本
└── SRG093XWR01A01_OCPU_QTH/      # 固件包
    ├── makefile                  # 顶层构建：AT / OPEN / clean
    ├── makefile.mk               # 源文件列表、编译选项
    ├── main_at.c / main_at.h     # AT 模式入口
    ├── main_oc.c                 # OPEN 模式入口
    ├── README.md
    ├── qth_app/
    │   ├── Ql_iotMain.c          # 业务逻辑：PK/PS、事件回调、物模型、OTA、透传
    │   └── makefile.mk
    ├── qthsdk/                   # SDK 头文件、libqthsdk.a、第三方依赖库
    │   ├── cloud/                # 云能力头文件
    │   ├── cloud/define/qth_cmdId.h
    │   ├── kernel/quos_ttlv.h    # TTLV 组包 API
    │   ├── extdeps/              # 第三方依赖库
    │   ├── network/              # 网络层
    │   ├── platform/             # HAL 平台适配
    │   ├── libqthsdk.a
    │   └── makefile.mk
    ├── mbedtls/                  # TLS 库源码
    └── tools/                    # aarch64 交叉工具链安装包
```

## 运行环境

| 项 | 要求 |
| --- | --- |
| 模组固件 | SRG093X-W Linux 镜像 |
| 编译环境 | 板端 `/opt/gcc`（aarch64 工具链 13.2.0） |
| 运行时依赖 | glib-2.0、pthread、mbedtl |
| 网络 | Wi-Fi |

---

# 注册移远云、创建产品与获取参数

## 名词说明

| 名词 | 定义 | 生成方 | 示例 |
| --- | --- | --- | --- |
| PK（ProductKey） | 产品编号，标识产品型号 | 创建产品时由平台生成 | `p11xxxx` |
| PS（ProductSecret） | 产品密钥，连云时校验产品身份 | 平台生成，与 PK 成对 | 大小写字母数字串 |
| DeviceKey | 设备编号，标识产品下的具体设备 | 模组提供，默认取 MAC/IMEI | 模组 MAC，如 `67E452xxxxxx` |
| DeviceName | 平台设备名 | 平台按 `qdp` + PK + DeviceKey 拼接 | `qdp<PK><DEVICE_KEY>` |
| 物模型（TSL） | 产品属性/服务的定义，如开关、亮度 | 在产品中定义 | 属性 1 = 开关(bool) |
| 透传 | 原样收发数据，平台不解析内容 | 无需定义 | 发送文本 `hello` |

## 注册账号与创建产品

### 注册 / 登录

1. 打开移远云开发者中心（IoT 平台），注册账号并完成实名或企业认证。
2. 登录后进入控制台。控制台设备列表分「本区域」与「跨区域」两个页签，设备的在线状态显示在与接入点对应的区域。

### 创建产品

1. 进入「产品管理」，点击「创建产品」。
2. 填写三项：
   - 产品名称：自定义，例如 `SRG093X-W-TEST`；
   - 所属品类：选最接近的项（如“网关”“智能灯”），该选项仅影响图标与默认物模型，不影响连云；
   - 通信方式：选 Wi-Fi。
3. 提交后产品出现在产品列表中。
4. 进入产品详情获得 ProductKey 与 ProductSecret。

## 参数清单与填写位置

| 参数 | 是否手工提供 | 获取方式 | 填写位置 |
| --- | --- | --- | --- |
| `<PK>` | 是 | 产品详情页三元组中的 ProductKey | 云固件 `qth_app/Ql_iotMain.c` 第 60 行 `DEMO_PK`；DEMO `main_demo.c` 顶部 `DEMO_PK` |
| `<PS>` | 是 | 同一处的 ProductSecret | 云固件 `qth_app/Ql_iotMain.c` 第 61 行 `DEMO_PS`；DEMO `main_demo.c` 顶部 `DEMO_PS` |
| `<DEVICE_KEY>` | 否 | 模组自动上报（默认取 MAC/IMEI），连云后可在日志 `Qth_configPrintCfgInfo` 的 `dk:` 行查看 | 无需填写 |
| `<DEVICE_NAME>` | 否 | 平台按 `qdp` + PK + DeviceKey 自动生成 | 无需填写，用于比对 |

### 填写 PK 与 PS

两个入口文件各有一组宏，取值来源相同。

云固件 `qth_app/Ql_iotMain.c` 第 59–65 行：

```c
#if (1 == CONFIG_CLOUD_ENABLE_DMPTYPE)
#define DEMO_PK "<PK>"
#define DEMO_PS "<PS>"
#elif (2 == CONFIG_CLOUD_ENABLE_DMPTYPE)
#define DEMO_PK "<PK_备用产品>"
#define DEMO_PS "<PS_备用产品>"
#endif /* CONFIG_CLOUD_ENABLE_DMPTYPE */
```

DEMO `main_demo.c` 文件头注释下方：

```c
#define DEMO_PK "<PK>"
#define DEMO_PS "<PS>"
```

填写步骤：

1. 在产品详情页复制 ProductKey 与 ProductSecret；
2. 打开需要编译的入口文件，把 `DEMO_PK`、`DEMO_PS` 引号内的字符串整体替换为实际值；
3. 只替换引号内的内容，`#define`、宏名、双引号、`#if` / `#elif` 分支结构保持不动；
4. 当前编译分支由 `CONFIG_CLOUD_ENABLE_DMPTYPE` 决定，取值 1 时使用第一组宏，改错分支不生效；
5. 两个入口文件都需填写，取值保持一致；
6. 保存后重新编译：云固件执行 `make OPEN`，DEMO 执行 `sh build_demo.sh`。宏在预处理阶段生效，未重新编译时改动不进入二进制。

### 无需填写的参数

| 参数 | 说明 |
| --- | --- |
| DeviceKey | 模组自动读取并上报，日志 `Qth_configPrintCfgInfo` 的 `dk:` 行即实际值 |
| DeviceName | 平台按 `qdp` + PK + DeviceKey 拼接，固件不填 |

## 物模型配置

### 适用场景

控制台的「属性设置」与「服务调用」依赖物模型。透传通道不依赖物模型。

### 配置步骤

1. 进入产品详情，打开「功能定义 / 物模型」。
2. 新增三个属性：

   | 标识符 | 类型 | 取值范围 | 对应固件宏 |
   | --- | --- | --- | --- |
   | `switch` | bool | true / false | `DEMO_DP_SWITCH = 1` |
   | `bright` | int | 0–100 | `DEMO_DP_BRIGHT = 2` |
   | `temp` | float | 无限制 | `DEMO_DP_TEMP = 3` |

3. 保存并发布物模型。
4. 平台分配的数据点 ID 不为 1/2/3 时，修改 `main_demo.c` 中的 `DEMO_DP_*` 宏并重新执行 `sh build_demo.sh`。

### 验证方法

1. 设备重启并连云后，控制台设备「属性」面板显示 `switch`、`bright`、`temp` 三个值，每 5 s 更新一次。
2. 在「在线调试」中将 `switch` 设为 `true`，板端日志出现 `downlink switch:1`，随后上报值变为 1。

### 未配置的影响

控制台对该设备提示“此设备没有物模型的功能”，属性设置入口不可用。透传通道不受影响，文本命令可正常收发。

## 参数修改位置与优先级

| 修改项 | 修改位置 | 生效方式 |
| --- | --- | --- |
| PK / PS | `qth_app/Ql_iotMain.c`（OPEN）或 `main_demo.c`（DEMO）顶部宏 | 重新编译、重启程序 |
| Wi-Fi 账号密码 | BLE 配网输入，或板端 `qth_config.bin` | 重启程序后自动读取 |
| 服务器接入点 | `Qth_configSetServer()` | 重新编译 |
| MQTT 心跳周期 | `Qth_configSetLifetime(秒)` | 重新编译 |

`Qth_configSetProductInfo(pk, ps)` 在程序启动时执行，优先级高于 `qth_config.bin`，会覆盖文件中的旧值。仅修改配置文件、不修改代码宏时不生效，现象为板端日志显示连云成功、控制台设备持续离线。修改产品时需同时确认代码宏与本地配置。

---

# 使用固件包

本章所有命令在板端串口终端执行，工作目录为 `/root/SRG093XWR01A01_OCPU_QTH_NEW`。前提：板子已完成 Wi-Fi 连接。

## 编译

```sh
cd /root/SRG093XWR01A01_OCPU_QTH_NEW
make OPEN        # 编译云固件，产物 .output/qth_linux.bin，约 1.88 MB
```

`make clean` 会删除 `.output` 下全部目标文件与产物，仅在需要全量重编时单独执行；编译后直接执行会导致 `qth_linux.bin` 被删除，需重新 `make OPEN`。

编译选项为 `-Werror -Wextra -Wshadow`，存在告警即编译失败。

DEMO 的编译方法见《QTH_DEMO应用指导》「编译与运行」。

## 运行

运行前先停止已在运行的实例。同名二进制只允许一个进程，重复启动会因同一 DeviceKey 二次登录被平台拒绝（`-17921`）：

```sh
killall qth_linux.bin
nohup stdbuf -oL -eL ./.output/qth_linux.bin > /root/qth_open.log 2>&1 &
tail -f /root/qth_open.log
```

`stdbuf -oL` 使日志行缓冲，便于实时查看。未加该参数时日志按 4 KB 块缓冲输出。

`tail -f` 会持续占用当前终端，查看完毕后按 `Ctrl+C` 退出，进程本身已在后台运行，不受影响。

日志时间戳由 SDK 内部时钟给出，与系统 `date` 的输出不一致（实测相差 8 小时），排查问题时按日志行的先后顺序判断，不要与系统时间直接比对。

## 运行现象

控制台侧现象：

| 位置 | 现象 |
| --- | --- |
| 设备列表 | `qdp<PK><DEVICE_KEY>` 显示在线 |
| 属性面板 | 显示产品已定义的数据点，数值静止不刷新 |
| 设备调试 - 上行数据 | 只有启动时一条 `hello`，之后无新数据 |
| 设备调试 - 下发透传 | 板端日志出现 `recv trans data` 与 hexdump，不回任何内容 |

云固件不在应用层周期上报，平台侧除心跳外无数据刷新。需要周期数据与命令响应时使用 DEMO，见《QTH_DEMO应用指导》。

## 切换云固件

DEMO 与云固件的编译产物同名（`.output/qth_linux.bin`），后编译的覆盖先编译的。运行过 DEMO 后切回云固件，重新执行 `make OPEN` 并重启进程：

```sh
make OPEN
killall qth_linux.bin
nohup stdbuf -oL -eL ./.output/qth_linux.bin > /root/qth_open.log 2>&1 &
```

`make OPEN` 仅重新链接（目标文件已存在），无需 `make clean`。也可在切换前备份 DEMO 二进制（`cp .output/qth_linux.bin /root/qth_demo.bin`），之后直接运行备份文件，不必重新编译。

若 DEMO 是通过替换 `main_oc.c` 内容编译的（未使用 `build_demo.sh`），切回前需先还原 `main_oc.c` 为原始内容，再执行 `make OPEN`。

## 连云参数与优先级

- `Qth_configSetProductInfo(pk, ps)` 优先级高于 `qth_config.bin`，代码宏覆盖文件中的值；
- 修改产品时需同时修改代码宏与本地配置，否则出现板端连云成功、控制台设备离线；
- 设备名规则：`qdp` + `<PK>` + `<DEVICE_KEY>`。

## 云平台下发通道

| 通道 | 主题 | 命令字 | 触发回调 |
| --- | --- | --- | --- |
| 透传/自定义数据 | `q/1/d/<DEVICE_NAME>/bus` | `0x0023` QTH_DPCMD_PASS_WRITE | `eventCb.transRecvCb` |
| 物模型属性设置 | `q/1/d/<DEVICE_NAME>/sys` | `0x0013` QTH_DPCMD_TSL_WRITE | `eventCb.ttlvRecvCb` |
| 期望值同步 | `q/1/d/<DEVICE_NAME>/sys` | `0x0019 / 0x001A` | `eventCb.desiredRecvCb` |
| 设备影子 | `q/1/d/<DEVICE_NAME>/sys` | — | `eventCb.shadowRecvCb` |
| NTP 校时 | `q/1/d/<DEVICE_NAME>/sys` | `0x00B9` | SDK 内部处理 |

上行主题：`q/2/d/<DEVICE_NAME>/{sys,bus,ota}`。

## 心跳与连接保活

SDK 内置 MQTT 心跳，日志形式：

```
fire MQTT ping to=120000 rep=3   →   quos_mqttPing  →  PINGRESP
```

| 项 | 说明 |
| --- | --- |
| 默认周期 | 120 s（`QTH_DEFAULT_LIFETIME`），仅空闲时发送 |
| 断链判定 | 连续 3 次无 `PINGRESP`（`rep=3`）后由 SDK 内部重连 |
| 配置接口 | `Qth_configSetLifetime(秒)`，需在 `Qth_devStart()` 之前调用 |
| 读取接口 | `Qth_configGetLifetime(&life)` |
| 平台侧在线可见 | 通过应用层数据上报（业务心跳）体现，见「DEMO 使用」 |

## 故障排查

### `make AT` 编译失败

```
main_at.c:10:10: fatal error: qhal_atcmd.h: No such file or directory
```

- 全包（qthsdk / qth_app / mbedtls / tools）与板端全盘均无 `qhal_atcmd.h`；
- `QHAL_AT_TABLE` 宏零命中，`libqthsdk.a` 无 AT 命令表相关符号；
- AT 命令表与回调源码未随包发布，需厂商补齐；
- `main_at.c` 的 socket 39999 框架完整，AT 指令走本地 socket，不依赖外网。

### 连云错误码

| 结果码 | 含义 | 处理方式 |
| --- | --- | --- |
| `-7170` | Wi-Fi 未连上路由器（SSID 不在范围或密码错误） | 确认 SSID 为 2.4 GHz 且已写入 `qth_config.bin` |
| `-7169` | 连接路由器超时 | 同上；确认热点开启且信号稳定 |
| `-17921` | 云端登录被拒（PK/PS 不匹配，或上一实例未退出） | 核对代码宏与平台三元组；先 `killall qth_linux.bin` |
| `errCode:0` 且控制台离线 | 设备连到了另一产品 | 见「板端在线、控制台离线」 |

### 板端在线、控制台离线

原因：控制台设备属于 PK_A，固件中 `DEMO_PK` 为 PK_B，两边各自连云成功，但平台上是两台不同设备。

排查：比对板端上行 topic 中的 `qdp<PK><DEVICE_KEY>` 与控制台设备名，并核对日志 `Qth_configPrintCfgInfo` 打印的 `pk`。

### 云端下行收不到

1. 检查板端是否出现 `PUB ... topic=q/1/d/.../bus`；
   - 无该日志：平台未发到本设备（设备名/PK 不一致，或发到了旧会话）；
   - 有该日志但未进回调：核对命令字（透传为 `bus` + `0x0023`，物模型为 `sys` + `0x0013`）。
2. 「设备调试」页的 Hex / Text 模式：Hex 模式下 `123456` 解析为 3 字节 `0x12 0x34 0x56`，非文本。
3. 固件刚重启时，平台向旧连接投递的报文不会到达设备，间隔 30 s 后重发。

### 控制台提示“此设备没有物模型的功能”

产品未配置物模型。此时仅透传通道可用；属性设置与服务调用需先在产品中导入物模型，且数据点 ID 与固件一致。

## 文件与日志位置

| 内容 | 路径 |
| --- | --- |
| 固件包 | `/root/SRG093XWR01A01_OCPU_QTH_NEW/` |
| 编译产物 | `.output/qth_linux.bin` |
| 本地配置 | `qth_config.bin`、`qth_config_BAK.bin` |
| OPEN 运行日志 | `/root/qth_open.log` |
| DEMO 运行日志 | `/root/qth_trial.log` |
| 编译日志 | `/root/build_demo2.log` 等 |

---

# DEMO 使用

DEMO 的使用说明位于独立文档：`QTH_DEMO应用指导.md`，与源码、编译脚本同放在 `Example/` 目录。

该文档包含以下内容：

1. 功能说明：上行假数据（物模型 5 s / 透传 10 s）、下行命令响应；
2. 编译与运行：`sh build_demo.sh`、日志查看方式；
3. 参数配置：`main_demo.c` 顶部 `DEMO_PK` / `DEMO_PS` / `DEMO_DP_*` 宏；
4. 下行命令表：`on`、`off`、`bright=NN`、任意文本；
5. 日志关键字：上手/连云/上报/下行/心跳对应的日志行；
6. 运行记录：一次完整验证的实测时间戳与内容；
7. 控制台操作步骤：进入设备调试页、发送命令、查看回传；
8. 故障排查：连不上热点、控制台离线、下行无响应、日志不实时。

DEMO 入口为 `main_demo.c`，与云固件入口（`main_oc.c` + `qth_app/Ql_iotMain.c`）相互独立，共用 `qthsdk/`、`mbedtls/` 与 makefile；DEMO 通过独立脚本 `build_demo.sh` 编译（脚本内用 `make -f -` 复用 `makefile.mk` 的参数，包内 `makefile` 保持原样），产物与应用固件同名（`.output/qth_linux.bin`），编译时互相覆盖。
