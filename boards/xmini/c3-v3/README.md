# Xmini C3 V3

板包对应 `xiaotai-xmini-c3-v3` 产品。这里保留板上有的零件、布线和内存配置；AI、通话、界面和联网功能由产品组合选定。

| 外设 | 布线和要点 |
| --- | --- |
| I2C0 | 编解码器和显示屏共用，400 kHz，启用内部上拉 |
| SSD1306 | 启动时探测 `0x3C`、`0x3D`；128×64 单色屏，没有触摸，横向和纵向都镜像，每次整屏刷新 |
| ES8311 | 启动时探测 `0x18`、`0x19`，读取芯片 ID `0x8311`；8 kHz，收发都是双槽；一个麦克风，增益默认 24 dB、最大 36 dB、每档 6 dB |
| 功放 | 高电平开 |
| 按键 | BOOT 键，GPIO9，上拉低有效，30 ms 消抖；松开满 80 ms 才算松开，按住时触点短暂断开不会算成两次 |

启动时读取 `VDD_SPI_AS_GPIO` eFuse 来选择下表的接线。只有音频芯片 ID 和屏幕地址都通过探测，才配置功放并继续启动。固件不写 eFuse。

| 接线 | eFuse 值 | I²C SDA / SCL | I²S MCLK / BCLK / WS / DIN / DOUT | 功放 |
| --- | --- | --- | --- | --- |
| V3 | 0 | 0 / 1 | 8 / 7 / 5 / 6 / 4 | GPIO10 |
| 原版 | 1 | 3 / 4 | 10 / 8 / 6 / 7 / 5 | GPIO11 |

配置面向 16 MiB Flash、没有 PSRAM 的板，日志走芯片原生 USB（USB-Serial-JTAG）。分区表包含 `nvs`、`phy_init` 和从 `0x10000` 到 Flash 末尾的应用分区 `factory`，没有 OTA 分区。

只支持 ESP-IDF 6.0 线，用 ESP-IDF 6.0.2 编译。在 Linux 或 WSL 的仓库根目录运行板级主机检查：

```sh
python3 -B tests/sdk/run.py --board xmini/c3-v3 --skip-dependency-tests -j 2
```

该检查运行正式板类及共享零件代码，核对描述符、上电顺序和出错回收，外设由主机夹具模拟。
