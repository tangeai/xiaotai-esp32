# 乐鑫 ESP-Mosaico（ESP32-S31，480×480 AMOLED）

板包对应 `xiaotai-mosaico` 产品。这里只写板子上有什么零件、怎么接线；AI、通话、界面和联网这些功能由产品组合决定。

ESP-Mosaico 是乐鑫的拼接式开发板，摄像头等模块可以拼在左右两侧。这个板包只用核心板自带的零件，拼接模块暂不使用。核心板有 V1.0 和 V1.2 两版，开机时自动识别，`AT+STATUS` 的 `+BOARD: coreboard revision=` 显示识别到的是哪一版；`AT+VERSION` 的 `revision=` 是板包的版本 1.2，两版都一样。

| 外设 | 布线和要点 |
| --- | --- |
| USB | 板上唯一的 USB 口接芯片的 USB 2.0 OTG。固件用 TinyUSB 在上面开一个串口（`303A:4001`，序列号是芯片 MAC），AT 指令和日志都走这个口，也支持烧录工具自动进下载模式，见下文 |
| 识别版本 | 在 GPIO0（SDA）/ GPIO1（SCL）上探测 IMU（`0x69`）或电量计（`0x55`）。有应答是 V1.0，没有应答是 V1.2 |
| I2C | V1.0：板上芯片和拼接模块都挂在 GPIO0 / GPIO1。V1.2：板上芯片移到 GPIO56（SDA）/ GPIO3（SCL），GPIO0 / GPIO1 留给模块。都是 400 kHz |
| 电源 | VCC_3V3 由 GPIO60 控制，低电平打开，给屏和模块排针供电。开机时用 PWM 在 50 ms 内缓慢打开，避免冲击电流拉低芯片的电源 |
| 屏 | 480×480 AMOLED，驱动芯片 CO5300，QSPI 接口，40 MHz：CS GPIO50，数据 GPIO36、51、35、9。时钟和复位两版正好相反：V1.0 时钟 GPIO44、复位 GPIO42；V1.2 时钟 GPIO42、复位 GPIO44。每次刷新 48 行，由 DMA 直接从 PSRAM 读出；没有背光，靠屏自己的显示开关关屏 |
| 触摸 | CST9217（V1.0）或 CST9220（V1.2），I2C 地址 `0x5A`，和编解码器在同一条总线上。复位脚没接，中断脚（GPIO6）不用 |
| ES8311 | I2C 地址 `0x19`；I2S0：MCLK GPIO54、BCLK 37、WS 49、芯片进 GPIO40、芯片出 GPIO52；16 kHz。采集双声道：第一路是麦克风，第二路是编解码器回采的播放声音，给回声消除用 |
| 编解码器供电 | 只有 V1.0 有：GPIO56 高电平打开 |
| 功放 | GPIO45 高电平打开 |
| 按键 | 核心板背面有三个键：POWER（Type-C 口旁边，按一下开机或关机）、Function（GPIO7，低电平表示按下，小钛把它当主按键）、BOOT（下载键）。板上没有复位键 |
| 电池 | 底板上有一块 65 mAh 锂电池，拔掉 USB 线板子也不断电；要断电按 POWER |

## 烧录

板上唯一的 USB 口接的是芯片的 USB OTG，小钛固件在上面开串口，也认烧录工具的复位信号，所以板子跑着小钛时不用按键就能烧录。在构建结束时打印的输出目录里运行（`COM46` 换成板子的串口）：

```sh
python tools/usb_download.py COM46 -- --chip esp32s31 --after watchdog-reset write-flash @flash_args
```

`tools/usb_download.py` 写仓库里的完整路径。它先让芯片重启进下载模式；这时芯片换成 ROM 自己的 USB 设备，电脑上的口名会变（Windows 上是另一个 COM 号），工具按 USB 序列号（芯片的 MAC）找到它，再交给 esptool 写入，写完用看门狗复位回到小钛。esptool 要认识 `esp32s31`，ESP-IDF 6.1 自带的版本可以。只写 `python tools/usb_download.py COM46` 时只进下载模式，打印下载口的口名。

板上的固件不是小钛、或者没起来时，手动进下载模式：按住 BOOT 再开机。

`flash_args` 里有引导程序（`0x2000`）：这样烧会换掉板子出厂带的引导程序，开机进不进 Vibe Mode 是它选的，换掉以后板子只启动小钛。

## 和 Vibe Mode 一起用

板子出厂带乐鑫的板上系统 Vibe Mode 和它自己的引导程序。小钛的分区和它一样：Vibe Mode 在 `vibe_mode` 分区，小钛装在应用槽 `main_app`。打包工具给这块板出的是 `.irisfw`，Vibe Mode 的安装包格式，里面是分区表和小钛的应用。

新装进应用槽的小钛先在试用期：开机后跑满 10 秒，零件 `xiaotai_part_launcher` 把它确认下来，以后重启都直接进小钛；确认之前重启或者卡住，引导程序就回到 Vibe Mode。

板子自带的引导程序是 ESP-IDF 6.2 编的，它开机时关掉 BBPLL，留给应用用到时再打开；ESP-IDF 6.1 编的应用默认它开着。所以同一个零件在小钛开机时先把 BBPLL 打开，然后才用到 80 MHz 等时钟（串口、屏幕的 SPI）。

## 主机检查

只支持 ESP-IDF 6.1 线。在 Linux 或 WSL 的仓库根目录运行板级主机检查：

```sh
python3 -B tests/sdk/run.py --board espressif/esp-mosaico -j 2
```
