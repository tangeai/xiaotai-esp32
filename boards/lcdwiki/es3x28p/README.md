# LCDWiki ES3C28P / ES3N28P 试机说明（未实机验证）

仅适用于 LCDWiki 2.8 英寸 ESP32-S3 N16R8、ILI9341V、ES8311，ES3C28P 有 FT6336G，ES3N28P 无触摸。不要用于 ESP32-32E、其他尺寸或不同接线版本。来源 tangeai/xiaotai-esp32，基线 781dcd4a，新增板型本地试编，不是官方发布。

## 写入与回退

1. 先核对丝印、芯片、16 MiB Flash 和安全状态。只在自己的普通未加密开发板上试；安全启动、加密或下载受限时停止。用 USB 数据线连接，关闭串口监视器。以下 esptool 5 命令用实际端口替换 COMx，使用独立空目录。
2. **写入前必须备份完整 16 MiB Flash**：`esptool --chip esp32s3 --port COMx read-flash 0x0 0x1000000 original.bin`。确认大小 16777216 字节，再读一份比对 SHA256，一致后离线保管。备份含隐私，不要上传。没有可用备份不要继续。
3. 核对包内 SHA256。**从 0x0 写合并镜像会覆盖引导、分区和应用，可能清除 NVS、Wi-Fi、绑定及设置**。合并文件按仓库规则只到应用末尾，不填满 16 MiB，不是 OTA 文件。无需先擦全片。命令：`esptool --chip esp32s3 --port COMx write-flash 0x0 LCDWiki_merged.bin`。无法连接时按住 BOOT，按放 RESET 后松 BOOT 再试。
4. 回退仅对同一块板：`esptool --chip esp32s3 --port COMx write-flash 0x0 original.bin`，校验后复位。会覆盖试机后的本地变化，不恢复云端关系。

## 首试顺序

- 两款共用一个镜像，版本 0.5.5。ES3C28P 正常识别触控时加载伴侣、闹钟和门禁；ES3N28P 或触控缺席时只注册伴侣和闹钟，不提供门禁。无触控时请以首页下方的当前选项及列表蓝框为准，单键并不能替代所有触摸控件。
- 不按 BOOT 复位，USB Serial/JTAG 观察 version、status，确认 lcdwiki-es3x28p、外部内存、无重启。先检查横屏 320x240、红蓝、反色、亮度、休眠和唤醒。
- 有触摸时逐角点按、滚动、返回；上电未探测到 0x38 则切按键模式。无触摸时在伴侣应用试 BOOT 单击下一项、双击确认、长按返回。不能假定所有触摸页面均能靠单键访问。可从本地串口用 AT+UI、AT+UI ACTIONS、AT+STATUS 查看，AT+AI START / STOP、AT+CALL ACCEPT / HANGUP、AT+ROOM 查控相应业务。
- 先低音量试扬声器、麦克风和双讲回声，再按需用自己的测试环境验配网、绑定、掉线重连、AI、微信及设备语音、房间、音频查看、闹钟与重启持久化。发现异常断电排查。网络发现沿用仓内 HTTP 默认，注意明文风险。不支持本地相机视频、拍照识图或 OTA 双分区；不启用 RGB、SD、电量采样。

## 工程依据

[厂商板页、原理图与示例](https://www.lcdwiki.com/zh/2.8inch_ESP32-S3_Display)；[屏初始化表](https://www.lcdwiki.com/res/ES3C28P/ILI9341V_Init.txt)。按仓内新板契约使用 ESP-IDF 6.0.3，执行 `python scripts/build.py lcdwiki/es3x28p`。
