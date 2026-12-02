# waveshare-2+1can-EAP

> 仓库地址：<https://github.com/zeenwee/waveshare-2plus1can-EAP>
> （GitHub 不允许仓库名里出现 `+`，会被强制改成 `-`，所以 URL 上拼作 `2plus1can`；
> 项目名本身仍是 `waveshare-2+1can-EAP`。）

**用两块 Waveshare ESP32-S3 板子，把 Tesla Model 3/Y（X179）的三对 CAN 总线全部接上。**

单块 `ESP32-S3-CAN-2CH` 只有两个 CAN 通道，而 X179 上有三对总线（Party / Body / Chassis）。
结果是常规 3/Y 上 **Advanced EAP 与扭矩 NAG 物理上二选一**——总有一半功能用不了。

本仓库加第二块板（`ESP32-S3-RS485-CAN`）补上第三路，把这个二选一解开：

|  | 板 1 | 板 2 |
|---|---|---|
| 硬件 | Waveshare **ESP32-S3-CAN-2CH** | Waveshare **ESP32-S3-RS485-CAN** |
| CAN A | XL2515 over SPI（GPIO 17/21/41/42） | **不存在**（本板没有 MCP2515） |
| CAN B | ESP32-S3 内置 TWAI（GPIO 15/16） | ESP32-S3 内置 TWAI（GPIO 15/16） |
| 接到 X179 | 13/14 Chassis + 9/10 Body | 2/3 Party |
| 面板拓扑 | Body + Chassis | Party only |
| 负责的功能 | Advanced EAP、TSL9 NAG、0x331 补发、TLSSC 恢复、EU Unlock/Summon R79、ISA 抑制、ULC 0x3F8、Body Controls、踏板 0x334、电池预热 | 扭矩 NAG |

**一份源码，两个产物。** 同一份代码用 `-DBOARD_WAVESHARE_S3_CAN_2CH` 或
`-DBOARD_WAVESHARE_S3_RS485_CAN` 编译，固件版本号两块板相同。

---

## 页面预览

下面是本仓库固件**实际渲染出来的面板页面**（用生产面板源码 + 离线模拟 API 生成，不会与固件漂移）。

**板 2（ESP32-S3-RS485-CAN）首次开机** —— 面板识别出「本板没有 CAN A」，
因此只提供唯一合法的拓扑选项「Party CAN only」，并隐藏本板跑不了的 Model Y L / Model S/X：

![板 2 首次开机设置页](docs/images/preview-dual-party-only-setup.png)

同一块板的中文界面：

![板 2 首次开机设置页（中文）](docs/images/preview-dual-party-only-setup-zh.png)

**板 1（ESP32-S3-CAN-2CH）首次开机** —— 两个 CAN 通道，两种拓扑可选：

![板 1 首次开机设置页](docs/images/preview-dual-body-chassis-setup.png)

**运行界面（桌面版）** —— CAN A 缺席、CAN B 承载 Party：

![运行界面](docs/images/preview-dual-dashboard.png)

**板 2 的功能面板** —— 车型卡片上只有 `✓ NAG`，`ADV EAP` 与 `EU UNLOCK` 被划掉：
板 2 上这两项跑不了（没有 Body CAN，也没有 Chassis CAN）：

![板 2 功能面板](docs/images/preview-dual-settings.png)

> 重新生成：`python tools/build_demo_preview.py <out.html> --lang en|zh --step vehicle|topology|turn`，
> 再用无头浏览器截图。预览驱动脚本只存在于生成的 HTML 里，不会进固件。

---

## 为什么这样分

X179 的三对总线分工是固定的，而 CAN 通道只有两个：

- **Advanced EAP** 需要 Body CAN + Chassis CAN 两路
- **扭矩 NAG** 需要 Party CAN 一路

单板要么接 Body+Chassis（没有 Party，扭矩 NAG 用不了），
要么接 Party+Chassis（没有 Body，Advanced EAP 用不了）。

两块板各管一路互不重叠的功能，就不存在二选一。

### 拓扑是角色驱动的，不是槽位写死的

本次实现把「物理控制器 ↔ 逻辑角色」从硬编码改成**拓扑表 + 板级能力集**：

- `vehicle_profile.h` 里的 `vehicleProfileCanARole()` / `vehicleProfileCanBRole()`
  是「哪个逻辑总线走哪根线」的唯一真值源，所有功能门控都从角色比较派生
- 新增第 4 种拓扑 `VEHICLE_TOPOLOGY_PARTY_ONLY = 4`（Party 走 CAN B，CAN A 无角色）
- 板型声明自己拥有哪些 CAN 控制器（`BOARD_CAN_CONTROLLERS`），
  拓扑需要的控制器必须是它的子集——没有 MCP2515 的板**不可能**选到要 CAN A 的拓扑
- NAG 引擎按**槽位**参数化（`nagProcessPartyFrame(rxf, slot)`），
  板 1 走 CAN A（MCP2515），板 2 走 CAN B（TWAI），逻辑完全一致

细节见 [docs/party-only-firmware-spec.md](docs/party-only-firmware-spec.md)
与 [docs/dual-board-plan.md](docs/dual-board-plan.md)。

---

## 功能矩阵

### 板 2 · Party only（CAN B = Party）

| 功能 | 状态 | 原因 |
|---|---|---|
| 扭矩 NAG（0x370） | ✅ | Party 在 CAN B |
| Advanced EAP / Auto Blinker 0x24A | ❌ | 没有 Body CAN，也没有 Chassis CAN |
| TSL9 NAG | ❌ | TSL9 走 Body CAN A 0x39B，归板 1 |
| EU Unlock / Summon R79 | ❌ | 需要 Chassis 总线 |
| ISA 抑制 | ❌ | 需要 Chassis 总线 |
| ULC 0x3F8 免确认 | ❌ | 需要 Chassis 总线 |
| TLSSC 恢复注入 / Banned Car | ❌ | 需要 Chassis 总线 |
| Body Controls | ❌ | 需要 Body CAN |
| 踏板 0x334 / AP Drive Profile | ❌ | 需要 Body CAN |
| 电池预热 | ❌ | 需要 Vehicle/Body 总线 |
| 0x331 补发 | ❌ | 走 Chassis 总线，归板 1 |

### 板 1 · Body + Chassis（CAN A = Body，CAN B = Chassis）

| 功能 | 状态 |
|---|---|
| Advanced EAP / Auto Blinker 0x24A | ✅ |
| TSL9 NAG（Body CAN A 0x39B） | ✅ |
| 0x331 补发（Chassis CAN B） | ✅ |
| TLSSC 恢复注入 / Banned Car | ✅ |
| EU Unlock / Summon R79 / ISA 抑制 / ULC 0x3F8 | ✅ |
| Body Controls / 踏板 0x334 / AP Drive Profile / 电池预热 | ✅ |
| 扭矩 NAG | ❌ Party 不在这块板上，归板 2 |

---

## 接线

### 板 2（ESP32-S3-RS485-CAN）

- X179 **2/3（Party）** → 板子 CAN 端子 H/L
- 本板 CAN 走数字隔离（π163E31）：逻辑侧地 = `GND`，隔离侧地 = `SGND`
- DC 输入 `J2 VIN/GND` 在**逻辑侧**，接车载 12V 不会破坏 CAN 隔离
- 固件不使用 RS485：GPIO 17/18/21 一个都没占，SPI 也不会初始化

### 板 1（ESP32-S3-CAN-2CH）

- X179 **13/14（Chassis）** → `CAN_1`（TWAI，GPIO 15/16）
- X179 **9/10（Body）** → `CAN_2`（XL2515，SPI）

完整针脚表见 [docs/WIRING_X179.md](docs/WIRING_X179.md)。
**接之前请用万用表实测**——X179 至少有 4 种电气变体（20/26 针、post-SOP10、X177），
照抄别人的针脚表可能接错总线。

---

## 下载

固件包在 GitHub Release 上（**pre-release**，未实车验证）：

<https://github.com/zeenwee/waveshare-2plus1can-EAP/releases/tag/v3.30.3-ws2ch.12>

| 资产 | 说明 |
|---|---|
| `T2CAN-3CAN-DualBoard-package.zip` | 完整固件包：两块板 × 中英文 `app.bin` + `FULLFLASH` 整片镜像、板 1 的引导/分区、刷机脚本、分区表校验器、`manifest.json`、`SHA256SUMS.txt`、接线与功能说明 |
| `T2CAN-ws2ch-v3.30.3-ws2ch.12-{en,zh}.app.bin` | 板 1 的应用镜像（写 `0x10000`） |
| `T2CAN-wsrs485-v3.30.3-ws2ch.12-{en,zh}.app.bin` | 板 2 的应用镜像（写 `0x10000`） |
| `T2CAN-ws2ch-v3.30.3-ws2ch.12-{en,zh}.factory.bin` | 板 1 的整片镜像（写 `0x0`，首刷/救砖） |
| `T2CAN-wsrs485-v3.30.3-ws2ch.12-{en,zh}.factory.bin` | 板 2 的整片镜像（写 `0x0`，首刷/救砖） |
| `manifest.json` | 本 release 8 份固件的 sha256、字节数、偏移量 |
| `SHA256SUMS.txt` | ZIP 内每个文件的哈希 |

> `manifest.json` 覆盖 release 里的 8 份固件；`SHA256SUMS.txt` 覆盖 ZIP 内的全部文件。

仓库 [`dist/`](dist/) 目录是固件存档：`.6`–`.10` 是上游单板的历史版本（与上游 release 同名同内容），
**双板线从 `.12` 开始**。`.11` 号段归上游（上游的 `.11` 是一条 pre-release），
本仓库不提供同名文件——避免出现「同名不同内容」的二进制。

> ### ⚠️ 不要用设备上的「Check for updates / Install update」升级双板固件
>
> 那个按钮读的是**上游单板仓库** `HalfBilt/t2can-waveshare-2ch` 的 release feed
> （`update_check.h` 里的 `T2CAN_FW_REPO` 是编译期写死的，`#ifndef` 保护，可由编译参数覆盖）。
>
> - **实测**：上游当前 `releases/latest` 是 `v3.30.3-ws2ch.10`，比本固件的 `v3.30.3-ws2ch.12` 旧，
>   所以现在点它不会弹更新。每日自动检查（默认关闭）只查询、**从不自动安装**。
> - **推断**：上游一旦发布 `.13` 以上的稳定版，这个按钮就会把**单 CAN 固件**推给双板设备，
>   手动点一下「Install update」就会装上去，丢掉 PARTY_ONLY 拓扑与板型门控。
>
> 双板升级请用网页里的 **Upload an Arduino application .bin**，或包内的 `FLASH-*.bat`。
> 想让更新器指向本仓库，在编译参数里定义 `T2CAN_FW_REPO="zeenwee/waveshare-2plus1can-EAP"` 即可。

---

## 刷机

```
flashing\FLASH-WS2CH.bat COM3       # 板 1
flashing\FLASH-RS485CAN.bat COM3    # 板 2（自带分区表读取与校验闸门）
```

两个脚本都只写 **app0 分区（0x10000）**，不动 bootloader / partitions / NVS——
车型、拓扑、危险区开关全部保留。

> **板 2 第一次刷之前必须先读它自己的分区表。**
> `FLASH-RS485CAN.bat` 会先读回 `0x8000`、用 `tools/verify_partition.py` 校验
> `app0` 是否在 `0x10000` 且 ≥ 1.82 MB，**不通过就自动中止**。
> RS485-CAN 属于微雪另一条产品线，分区表不一定和 2CH 板一样。

### 面板设置

- **板 2**：设置 → 接线 → 拓扑 → **Party only**
- **板 1**：设置 → 接线 → 拓扑 → **Body + Chassis**
- 板 2 的「单 CAN 模式」开关不可用（本板根本没有 CAN A，接口返回 409）
- 板 1 若之前开着「单 CAN 模式」，**关掉再重启**即可恢复双 CAN，不需要重刷固件

---

## 编译

需要 Arduino CLI 1.5+、`esp32:esp32@3.3.12`、`autowp-mcp2515@1.3.1`、Python 3 + zopfli。
详见 [docs/BUILD.md](docs/BUILD.md)。

```powershell
# 板 2：单总线 Party
.\Compile-T2CAN-Variants.ps1 -ProjectPath . -Board rs485can

# 板 1：双 CAN
.\Compile-T2CAN-Variants.ps1 -ProjectPath . -Board ws2ch
```

脚本会依次编译英文与中文界面，把最终产物写进 `Final-Build/`。
只改了一侧界面时可以用 `-Language zh-CN`（或 `en`）只编那一侧，产物文件名不变：

```powershell
.\Compile-T2CAN-Variants.ps1 -ProjectPath . -Board rs485can -Language zh-CN
```

### 测试

```powershell
python device_read/run_tests.py .        # 或等价的仓库测试入口
```

仓库测试套件共 205 个用例。**本机没有 C++ 编译器时**，所有 C++ host 用例会因
`FileNotFoundError` 失败——这是环境限制，不是代码问题，判定回归必须与基线做
**集合比对**（本次改动：基线 204/46/158 → 205/47/158，零新增失败）。

新增 `tests/test_party_only_topology_static.py` 直接从 `vehicle_profile.h`
**解析真实角色表**再算真值表，覆盖角色表、拓扑族、板级能力集门控、
PARTY_ONLY 下 Chassis/Body 系功能全 false、板 1 老拓扑行为不变。

---

## 仓库结构

```
T2CAN-Universal-v3.30.3-LP_YL.ino   主 sketch
pin_config.h                        板型选择 / CAN 控制器能力集 / 引脚
vehicle_profile.h                   拓扑角色表（唯一真值源）+ 板级门控
can_core.h / can_runtime.h          NAG 引擎（槽位参数化）与 CAN 运行时
vehicle_logic.h / web_api.h         功能门控与 Web API
dashboard_source.html               英文面板源码
zh-CN/                              中文面板源码
flashing/                           刷机脚本与分区表校验工具
docs/                               接线、构建、变更记录、双板方案与实现规格
tests/                              测试套件
tools/                              面板构建、发布等工具
```

---

## 与上游的关系

本仓库**基于**以下 GPL-3.0 项目，在其之上增加了双板拓扑驱动重构：

- [HalfBilt/t2can-waveshare-2ch](https://github.com/HalfBilt/t2can-waveshare-2ch) —— 本仓库的直接来源（单板双 CAN 版）
- [06066060606060/t2can-universal-unlock](https://github.com/06066060606060/t2can-universal-unlock) v3.30.3 (commit `7463e08`) —— 基础上游
- [baicyber/t2can-no-reboot](https://github.com/baicyber/t2can-no-reboot) —— 0x331 免重启模块
- [YemaoLuo/t2can-universal-unlock](https://github.com/YemaoLuo/t2can-universal-unlock) PR #34 —— Waveshare 引脚支持
- 硬件：[waveshareteam/ESP32-S3-CAN-2CH](https://github.com/waveshareteam/ESP32-S3-CAN-2CH)

上游单板项目的完整说明保留在
[README.upstream.md](README.upstream.md)（另有 [English](README.upstream.en.md) ·
[Français](README.upstream.fr.md) · [中文](README.upstream.zh-CN.md)）。

### Credits & license

- Upstream: [06066060606060/t2can-universal-unlock](https://github.com/06066060606060/t2can-universal-unlock) (GPL-3.0)
- No-reboot: [baicyber/t2can-no-reboot](https://github.com/baicyber/t2can-no-reboot)
- Waveshare support: [YemaoLuo/t2can-universal-unlock](https://github.com/YemaoLuo/t2can-universal-unlock) PR #34
- Hardware: [waveshareteam/ESP32-S3-CAN-2CH](https://github.com/waveshareteam/ESP32-S3-CAN-2CH)

**Distributed under GPL-3.0; upstream `LICENSE.txt` and notices are kept.**
本仓库为上游 GPL-3.0 作品的衍生作品，同样按 GPL-3.0 分发。

---

## Disclaimer and scope

This project is for **CAN protocol research, embedded study and bench validation only** — on a
closed course, a test bench, or your own car. Source, firmware, docs and the installer are provided
**AS IS**, without warranty of any kind.

- **Not for road use.** Never use it on public roads, in traffic, or anywhere a fault could
  endanger people or property, and never on rental, fleet, shared or third-party vehicles.
- **Not a cracking tool.** It exists for interoperability research. It does not provide, condone
  or support bypassing manufacturer security, paid feature licensing, regional restrictions or
  regulation, and no unlocking service is offered.
- **You own the risk.** Driver assistance and vehicle control are safety-critical. Any non-OEM
  firmware that injects CAN frames can leave the car in an unexpected state. You are responsible
  for every frame your installation puts on the bus.
- **Never operate the console while driving.** Not the panel, not the USB logger, not the
  terminal.

上游单板项目的完整免责条款见 [README.upstream.md](README.upstream.md#disclaimer-and-scope)。

---

## 已查清的两件事

### 板 2 的分区表 —— 已实测确认与板 1 相同

微雪官方出厂固件 `ESP32-S3-RS485-CAN.bin`（整片镜像）里的分区表，与板 1 实测的分区表**逐字节相同**：

```
otadata @ 0x9000 (0x5000)      app0 @ 0x10000 (3 MB, subtype 16)
nvs     @ 0xE000 (0x2000)      app1 @ 0x310000 (3 MB, subtype 17)
spiffs  @ 0x610000 (0x9E0000)  dump @ 0xFF0000 (0x10000)
```

所以板 2 也可以安全整片烧，release 里提供了板 2 的 factory 镜像。刷机脚本的读回校验闸门仍然保留（读回 `0x8000`，校验 `app0` 在 `0x10000` 且 ≥ 1.82 MB，不通过就中止）。

### `0x370` 的总线归属 —— 在 Party 总线上

板 2 唯一的功能是扭矩 NAG，它靠 Party 总线上的 `0x370`。这一条现在有据可依：

- 上游 t2can 的功能矩阵：NAG torque method 在 **CAN A (Party)** 上读写 `0x370`、`0x257`、`0x399`（read → modify → send）
- 上游 CHANGELOG 的实车抓包记录：Party CAN 上同时存在 `0x399 DAS_status` 与 `0x370 EPAS_sysStatus`
- 社区项目 `flipper-tesla-fsd` 的实测：`0x370` 在 13/14 Chassis 上以 100 Hz 出现且不是网关转发副本，同时它明确指出 **nag killer 应 tap Party (2/3)**，并有双 CAN T-2CAN 在 2/3 上跑通的实例

两者并不冲突：`0x370` 在 Chassis 上是原生帧，在 Party 上是网关转发的副本，固件改写的是 Party 那一路。上游代码里 `apStateOnThisSlot` 明确处理了「单总线 Party 布局」，正是本仓库的 PARTY_ONLY 拓扑。

**结论：板 2 具备扭矩 NAG 的完整数据来源**（目标帧 `0x370`、AP 状态帧、转向帧 `0x257` 同属一条 Party 线），闭环在板 2 内部完成，不需要跨板通信。AP 状态帧 ID（`0x399` vs `0x39B`）是面板 LAB 的参数（AP STATE ID），随时可改，不是拓扑层面的问题。

---

## 仍待实物验证

双板组合尚未装车验证。已编译通过、已跑回归（205 项测试，零新增失败），但实车效果仍需实测：
把板 1 接 13/14 + 9/10、板 2 接 2/3，装好后逐项确认：板 2 的扭矩 NAG 是否真的生效、板 1 的 Advanced EAP 是否正常、NVS 设置是否保留。
