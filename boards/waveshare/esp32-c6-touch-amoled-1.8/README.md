# 微雪 ESP32-C6-Touch-AMOLED-1.8

板包对应 `xiaotai-waveshare-c6-amoled` 产品。这里保留板上有的零件、布线和内存配置；AI、通话、界面和联网功能由产品组合选定。

| 外设 | 布线和要点 |
| --- | --- |
| I2C0 | GPIO8（SDA）/ GPIO7（SCL），400 kHz；扩展芯片、触摸和编解码器共用 |
| TCA9554 | `0x20`；P4 屏复位、P5 触摸复位（都是低电平复位），P7 功放（高电平开） |
| CO5300 + CST820 | 1.8 寸 AMOLED，竖放使用，界面 368×448；控制器不支持行列互换，画面按控制器帧原样写，玻璃从控制器帧第 16 列开始；QSPI（SPI2）：GPIO0（SCLK）、1～4（D0～D3）、5（CS），40 MHz；没有背光，熄屏用屏自己的显示开关；控制器要求刷新区域从偶数行、偶数列开始 |
| ES8311 | `0x18`；I2S0：GPIO19（MCLK）、20（BCLK）、22（WS）、21（DIN）、23（DOUT）；8 kHz 单声道 |
| BOOT 键 | GPIO9，上拉低有效 |

ESP32-C6 没有 PSRAM：板描述写 `"external_ram": false`，选型器按小内存配置产品。屏幕按 16 行一条分条刷新，条带缓冲约 11.5 KiB，放在内部 RAM。只支持 ESP-IDF 6.1 线。

配置面向 16 MiB Flash。分区表只有 `nvs`、`phy_init` 和接近 16 MiB 的应用分区 `factory`，没有 OTA 分区。

在 Linux 或 WSL 的仓库根目录运行板级主机检查：

```sh
python3 -B tests/sdk/run.py --board waveshare/esp32-c6-touch-amoled-1.8 --skip-dependency-tests -j 2
```

该检查运行正式板类及共享零件代码，核对描述符、复位顺序和触摸坐标。外设由主机夹具模拟；屏幕、触摸、收音、扬声器和联网效果还要在真机上逐项验收。
