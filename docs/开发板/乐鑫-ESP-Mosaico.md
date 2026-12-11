# 乐鑫 ESP-Mosaico

[开发板列表](README.md) · [快速开始](../快速开始.md) · [使用说明](../使用说明.md)

乐鑫的拼接式开发板，主芯片是 ESP32-S31，480×480 方形 AMOLED 触摸屏，摄像头等模块可以拼在左右两侧。板子出厂带乐鑫的板上系统 Vibe Mode，小钛可以直接从 Vibe Mode 装上，不用接电脑。

| 项目 | 内容 |
| --- | --- |
| 芯片 | ESP32-S31 |
| 屏幕 | 480×480 AMOLED 触摸屏 |
| 摄像头 | 不用（拼接模块暂不使用） |
| 安装 | 在 Vibe Mode 里输入编号 `200373` |
| 核心板版本 | V1.0、V1.2，开机时自动识别 |
| 烧录和看日志用的 USB 口 | 板上唯一的 USB-C 口（芯片的 USB OTG，小钛在上面开一个串口） |

## 功能

AI 对话（也能说“你好小钛”唤醒，对话时可以让它调音量）、设备对讲、微信通话、多人对讲、实时查看（声音）、声音识别。界面是精简彩屏主题，首页站着[屏幕人物](../功能/屏幕人物.md)，点她就开始对话，回答的字幕叠在她身前。

没有门禁、闹钟和视频通话。

## 安装

### 从 Vibe Mode 装（推荐）

不用电脑，也不清掉板子自带的系统：

1. 关机状态下长按电源键开机，进入 Vibe Mode，连上 Wi-Fi。
2. 在 Vibe Mode 里添加 IDEA，输入编号 `200373`，下载并设为开机应用。
3. 板子重启后进入小钛，接着按[快速开始](../快速开始.md#3-配网)配网和绑定；屏幕直接出了绑定页的，跳过配网。

想回到 Vibe Mode：按住 AI 键（核心板背面的 Function 键）再上电，等 Vibe Mode 出来后松开。小钛不改动 Vibe Mode，下次正常上电仍然进小钛。

### 从源码编译后烧录

自己编译：

```sh
python scripts/build.py espressif/esp-mosaico --idf 6.1
```

需要 ESP-IDF 6.1 和 6.1 线的 TiRTC 包（见 [`components/tirtc_sdk/README.md`](../../components/tirtc_sdk/README.md)）。板子跑着小钛时不用按键就能烧录，命令见板包里的 [`README.md`](../../boards/espressif/esp-mosaico/README.md#烧录)；板上不是小钛时，按住 BOOT 再开机进下载模式。用 `flash_args` 整套烧录会换掉板子出厂带的引导程序，之后板子只启动小钛；想保留 Vibe Mode，用上面的编号安装。

## 给开发者

| 项目 | 内容 |
| --- | --- |
| 编译 | `python scripts/build.py espressif/esp-mosaico --idf 6.1` |
| 产品清单 | `products/xiaotai-mosaico/product.json` |
| 板包 | `boards/espressif/esp-mosaico/`，引脚、外设、两版核心板的差别和 Vibe Mode 分区见其中的 `README.md` |
| 串口 | 芯片 USB OTG 上的 USB 串口（TinyUSB），可以输入 `status` 等[串口命令](../AT指令.md) |
| 和 Vibe Mode 共用闪存 | 分区和 Vibe Mode 一样，小钛装在应用槽 `main_app`；零件 `xiaotai_part_launcher` 在开机跑满 10 秒后确认这次安装 |
