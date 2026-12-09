# 微雪 ESP32-C6-Touch-AMOLED-1.8

[开发板列表](README.md) · [快速开始](../快速开始.md) · [使用说明](../使用说明.md)

1.8 寸 AMOLED 触摸屏的小板，竖着用，主芯片是 ESP32-C6。它没有外部内存（PSRAM），所以用的是精简界面：首页上方是时间和日期，中间是一个圆形的对话按钮，按钮上画着简单的表情，颜色表示它在做什么。没有摄像头，适合放在桌上说话、接打电话。

| 项目 | 内容 |
| --- | --- |
| 芯片 | ESP32-C6 |
| 屏幕 | 1.8 寸 AMOLED 触摸屏，竖放，界面 368×448 |
| 摄像头 | 无 |
| 固件关键字 | `waveshare-esp32c6-amoled-1.8` |
| 发布说明里的名字 | 微雪开发板 · ESP32-C6（1.8 寸 AMOLED） |
| 烧录时的芯片名 | `esp32c6`（只在用命令行烧录时要填） |
| 烧录和看日志用的 USB 口 | 板上的 USB-C 口（芯片原生 USB） |

## 功能

AI 对话、设备对讲、微信语音通话、多人对讲、实时查看（声音）。

- **AI 对话**：点首页中间的圆形按钮开始。对讲时按钮放大到屏幕上半部分，外圈随声音亮起，字幕在下面，跟着说话一页一页翻。没有唤醒词。
- **对话时让它做事**：调音量、问时间、呼叫联系人。要先在控制台给 AI 角色配上设备插件，见[AI 对讲里的设备功能](../功能/AI设备功能.md)。
- **设备对讲、微信语音通话**：在联系人里选人呼叫，来电时在屏幕上接听或挂断。
- **实时查看**：手机上能听到板子这边的声音。

和别的板相比，它没有 AI 看图、视频通话、声音识别、闹钟和门禁，屏幕亮度也不能调。

## 烧录

按[快速开始](../快速开始.md#2-烧录)的步骤做，下面是这块板要注意的：

- **固件文件**：在 [Releases](https://github.com/tangeai/xiaotai-esp32/releases) 的 Assets 列表里下载 `v<版本>_waveshare-esp32c6-amoled-1.8_merged.bin`，`<版本>` 是版本号。
- **命令行烧录**：芯片名写 `esp32c6`。
- **下载模式**：芯片等待电脑写入固件的状态。这块板不用手动进，烧录工具会让芯片自动进入。

烧录完成后屏幕出现「连接 Wi-Fi」页，说明烧录成功，接着按[快速开始](../快速开始.md#3-配网)配网和绑定。屏幕没有变化时，拔掉 USB 线再插回去；仍然黑屏或不停重启，看[常见问题](../常见问题.md#烧录)。

## 给开发者

| 项目 | 内容 |
| --- | --- |
| 硬件 | ESP32-C6，16 MB Flash，没有 PSRAM；CO5300 AMOLED（QSPI）、CST820 触摸、ES8311 编解码器 |
| 编译 | `python scripts/build.py waveshare/esp32-c6-touch-amoled-1.8 --idf 6.1`，只有 ESP-IDF 6.1 这条线，要 6.1 线的 TiRTC 包（见 [`components/tirtc_sdk/README.md`](../../components/tirtc_sdk/README.md)） |
| 产品清单 | `products/xiaotai-waveshare-c6-amoled/product.json` |
| 板包 | `boards/waveshare/esp32-c6-touch-amoled-1.8/`，引脚和外设见其中的 `README.md` |
| 界面 | 精简彩屏主题 `theme_compact`，给没有外部内存的竖屏彩屏用 |
| 串口 | 芯片原生 USB。默认固件只输出日志；要用[串口命令](../AT指令.md)，编 `diagnostics` 变体：`python scripts/build.py waveshare/esp32-c6-touch-amoled-1.8 --idf 6.1 --variant diagnostics` |

所有内容都放在芯片的内部内存里（约 400 KB 堆），通话库的线程栈、下行缓冲和界面内存都按这块板实测的用量定，写在产品清单的 `parameters` 里。
