# flashing · 刷机工具

刷机脚本与分区表校验工具。**只写 app0 分区（0x10000）**，不动 bootloader /
partitions / NVS——车型、拓扑、危险区开关全部保留。

## 用法

```
FLASH-WS2CH.bat COM3        # 板 1：Waveshare ESP32-S3-CAN-2CH（双 CAN）
FLASH-RS485CAN.bat COM3     # 板 2：Waveshare ESP32-S3-RS485-CAN（单总线 Party）
```

不传端口参数时默认 `COM3`。脚本会自动在 `tools\esptool.exe`、PATH 中寻找 esptool。

## 脚本做了什么

### FLASH-WS2CH.bat（板 1）

1. 备份 NVS（0x9000）与 otadata（0xE000）到 `backup-COMx\`
2. 写 app0 @ 0x10000
3. 回读校验

### FLASH-RS485CAN.bat（板 2）

1. 备份 NVS 与 otadata
2. **读回本板自己的分区表**（0x8000 / 0x1000）
3. **校验分区表**：app0 必须在 `0x10000` 且大小 ≥ 1.82 MB，不通过直接中止
4. 写 app0 @ 0x10000
5. 回读校验

> 板 2 属于微雪另一条产品线，分区表不一定和 2CH 板一样。
> 脚本内置的闸门就是为了避免把 app 镜像写到错误的分区地址上。

## verify_partition.py

单独校验一份读回的分区表：

```
python verify_partition.py backup-COM3\partitions-read.bin
```

只依赖 Python 标准库。输出会列出每条分区条目，并给出 app0 起始地址与容量的判定。

## 手动刷机（等效命令）

```powershell
# 读分区表
esptool --port COM3 --before usb-reset --after no-reset --baud 460800 read-flash 0x8000 0x1000 part.bin

# 写 app0
esptool --port COM3 --before usb-reset --after hard-reset --baud 460800 write-flash --flash_mode dio --flash_freq 80m --flash_size 16MB 0x10000 app.bin

# 回读校验
esptool --port COM3 --before usb-reset --after no-reset --baud 460800 verify-flash 0x10000 app.bin
```

> esptool 在 Windows 下不能处理中文路径，请把固件放在纯 ASCII 路径下。

## 固件

当前源码按板型生成中文界面。PowerShell 构建产物在仓库的 `Final-Build/` 下（见 [构建说明](../docs/BUILD.md)）。

| 文件 | 用途 |
|---|---|
| `T2CAN-Universal-v3.30.3-LP_YL.ws2ch.zh-CN.OTA.bin` | 板 1（中文界面） |
| `T2CAN-Universal-v3.30.3-LP_YL.wsrs485.zh-CN.OTA.bin` | 板 2（中文界面） |

`.FULLFLASH.merged.bin` 是整片 16 MB 镜像，只在板子已经变砖、或需要连引导程序
一起更换时才用；用之前务必先确认本板分区表一致。
