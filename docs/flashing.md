# Flashing the firmware · 烧录固件

[English guide](../README.md) · [中文使用说明](../README.zh-CN.md)

These instructions apply only to the **M5Stack StickS3, 8 MB flash / 8 MB PSRAM**. The firmware bundle includes a `firmware` directory with four images. A source-only checkout can be flashed using PlatformIO as described in the guides above.

仅适用于 **M5Stack StickS3，8 MB Flash、8 MB PSRAM**。固件包的 `firmware` 目录有四个镜像。只有源码时，请按上方使用说明通过 PlatformIO 编译和烧录。

**Back up first.** This replaces the bootloader, partition table, boot selection and application. A different partition layout can make old data inaccessible. Use a data cable and disconnect other boards. Verify the port before writing. Never share a full-device backup.

**烧录前先备份。** 烧录会替换引导程序、分区表、启动选择和应用。分区变化可能导致旧数据无法读取。请使用数据线，拔掉其他开发板，并确认目标端口。整机备份可能包含无线网络凭据，请勿分享。

## 1. Prepare · 准备

From the extracted bundle's root, use a Python environment with [esptool 4.9.0](https://docs.espressif.com/projects/esptool/en/release-v4/esp32s3/esptool/basic-commands.html). Verify file hashes against `SHA256SUMS` before flashing. On macOS, use `shasum -a 256 -c SHA256SUMS`. On Linux, use `sha256sum -c SHA256SUMS`.

在解压后的根目录下运行以下命令。先按 `SHA256SUMS` 核对文件校验值。请在隔离的 Python 环境安装 esptool。拔插开发板，对比前后的串口列表。

```sh
python -m pip install esptool==4.9.0
python -m serial.tools.list_ports
```

## 2. Write · 写入

Replace `PORT` with the verified port and close any serial monitor. If automatic reset fails, follow the [StickS3 instructions](https://docs.m5stack.com/en/core/StickS3) to enter download mode before retrying.

把 `PORT` 替换成已确认的端口，关闭正在占用端口的串口监视器。如果不能自动进入下载模式，请按 [StickS3 官方说明](https://docs.m5stack.com/zh_CN/core/StickS3) 操作后再试。

```sh
python -m esptool --chip esp32s3 --port PORT --baud 460800 write_flash --flash_mode dio --flash_freq 80m --flash_size 8MB 0x0000 firmware/bootloader.bin 0x8000 firmware/partitions.bin 0xe000 firmware/boot_app0.bin 0x10000 firmware/firmware.bin
```

## 3. Check · 检查

Wait for the screen to show a reading. Open a serial terminal at 115200 baud, send `HELP`, then follow the calibration steps in the guide.

等待屏幕出现读数。用 115200 波特率打开串口，发送 `HELP`，再按照使用说明校准。
