# T2CAN · Waveshare ESP32-S3-CAN-2CH 构建与发布说明

## 固定依赖

| 项目 | 值 |
|---|---|
| Arduino CLI | 1.6.0 |
| 核心 | `esp32:esp32@3.3.12` |
| 库 | `autowp-mcp2515@1.3.1` |
| FQBN | `esp32:esp32:esp32s3:FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,USBMode=hwcdc,CDCOnBoot=cdc,PSRAM=opi,LoopCore=1,EventsCore=1` |
| 额外宏 | `-DBOARD_WAVESHARE_S3_CAN_2CH` |

`PSRAM=opi` 必须显式给出。这块板是 ESP32-S3R8（8 MB 八线 PSRAM），菜单默认的 quad 会让
固件起不来。

## 生成 WS2CH 中文发布产物

```powershell
python tools/release.py `
  --arduino-cli <arduino-cli.exe> `
  --esptool <esptool.exe> `
  --boot-app0 <esp32核心目录>/tools/partitions/boot_app0.bin `
  --out dist
```

脚本做的事：

1. 从唯一生产面板源码 `dashboard_source.html` 生成中文 `index_html.h`。界面使用系统字体；
2. 编译一次 WS2CH 固件；
3. 校验：镜像大小、`esptool image-info` 段、必须存在的函数符号与功能字符串；
4. 生成整片镜像（`esptool merge-bin`，`0x0` 起）；
5. 写 `dist/manifest.json`（字节数与 SHA-256）。

任何一项校验失败都会非零退出，不会产出“看起来成功”的包。

### 校验为什么要看字符串

单调用点的 `static` 函数会被内联，`.text` 里没有符号。所以 `REQUIRED_SYMBOLS` 只列出
多处调用的函数；单点函数改用“只有它才会写出的字符串”证明（例如
`<BODY>Success</BODY>`、`webLoopMaxGapMs`、`331replay`）。

## 按板型构建中文固件

```powershell
powershell -File Compile-T2CAN-Variants.ps1 -ArduinoCli <arduino-cli.exe> -Python <python.exe>
```

默认板型为 WS2CH。产物在 `Final-Build/`，命名为 `*.ws2ch.zh-CN.OTA.bin` 和 `*.ws2ch.zh-CN.FULLFLASH.merged.bin`。

## 发布清单

本次 WS2CH 发布包括 `T2CAN-ws2ch-v<版本>-zh.app.bin`、`T2CAN-ws2ch-v<版本>-zh.factory.bin` 和相应的 `manifest.json`。版本取自主 sketch 的 `FW_VERSION`。归档目录可能同时包含历史中英文镜像，上传文件以本次清单为准。

网页刷写从 `web/manifest-zh.json` 读取版本和整片镜像的相对路径，当前指向 `web/bin/factory-zh.bin`。更换网页版本时应同时核对清单版本、起始偏移（0）及镜像与发布清单的 SHA-256。仅更新面板源码不会改变网页已提供的固件。

`python tools/build_site.py` 从同一中文面板生成网页总览和离线演示。GitHub Pages 发布 `web/` 目录的内容，目录内的相对路径须保持一致。

### 发布前检查

- 确认 WS2CH 中文镜像通过 `release.py` 的全部校验，并核对网页清单与发布清单。
- 核对 README 中的接线表与 `docs/WIRING_X179.md` 一致。
- 延续现有发布约定，未经实车验证的版本以 GitHub pre-release 发布，并在发行说明中标明验证范围。面板查询的 `/releases/latest` 只列正式版。

## 不要做的事

- 不要为了“更实时”去调 CAN 任务优先级或循环节拍；上游的时序是唯一被验证过的部分。
- 不要在 `loop()` 主干里加阻塞调用；`loop()` 只做 1 秒节拍。
- 不要把 `WiFi.mode()` 从 `WIFI_AP_STA` 改成 `WIFI_STA`：热点是唯一的救砖通道。
