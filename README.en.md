<h1 align="center">XiaoTai 小钛</h1>

<p align="center">Open-source firmware that lets ESP32 dev boards chat with AI, make WeChat calls, talk to each other and stream live view</p>

<p align="center">
  <a href="https://github.com/tangeai/xiaotai-esp32/releases/latest"><img src="https://img.shields.io/github/v/release/tangeai/xiaotai-esp32?label=release&color=2ea44f" alt="Latest release"></a>
  <a href="https://xiaotai.chat/web-flasher/"><img src="https://img.shields.io/badge/web%20flasher-xiaotai.chat-1f9cf0" alt="Web flasher"></a>
  <a href="docs/开发板/README.md"><img src="https://img.shields.io/badge/ESP32-S3%20%7C%20P4%20%7C%20S31%20%7C%20C3-e7352c" alt="ESP32-S3, P4, S31, C3"></a>
  <a href="https://github.com/tangeai/xiaotai-esp32/discussions"><img src="https://img.shields.io/badge/Discussions-ask%20%C2%B7%20show%20your%20board-8957e5" alt="Discussions"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-blue" alt="MIT license"></a>
</p>

<p align="center"><a href="README.md">中文</a> · <b>English</b></p>

<p align="center">
  <a href="docs/assets/home/xiaotai-overview.gif"><img src="docs/assets/home/xiaotai-overview.gif" alt="XiaoTai overview: AI chat, WeChat calls, device intercom and live view" width="750"></a>
</p>

<p align="center"><b>Try it without installing anything</b>: pick your board → flash it with the <a href="https://xiaotai.chat/web-flasher/">XiaoTai Web Flasher</a> → join Wi-Fi → bind, then say “你好小钛” (“Hello XiaoTai”).</p>

XiaoTai is firmware: the program that runs on the board. Write (flash) it to a supported ESP32 board with a screen, connect it to Wi-Fi, and the board can:

| Feature | How it works |
| --- | --- |
| AI chat | Say “你好小钛” or tap the face on the screen and start talking; you can interrupt while the AI is answering |
| Device intercom | Tap another device in Contacts; once it answers, both sides talk |
| WeChat calls | WeChat on a phone and the device can call each other; answer on the device screen |
| Group talk | Several devices join the same room and push to talk |
| Live view | Watch the device camera from a phone or a web page and talk to the device. Boards without a camera share audio only |

The on-device interface, the voice prompts and the documentation are in Chinese.

<p align="center">
  <img src="docs/assets/screens/strip-overview.png" alt="Device screens: home, AI listening, incoming call, contacts" width="820">
</p>
<p align="center"><sub>Four pages on the device screen: home, AI listening, incoming call, contacts.</sub></p>

## Supported boards

The five touch-screen boards other than the C6 AMOLED and ESP-Mosaico support AI chat, device intercom, WeChat calls, group talk, alarms and door entry; they differ in screen, live view and a few extra features. The Waveshare ESP32-C6 AMOLED is a small 1.8" portrait board without external RAM; it has AI chat, device intercom, WeChat calls, group talk and live view (audio). Espressif's ESP-Mosaico is a modular board with a 480×480 square screen; it has AI chat, device intercom, WeChat calls, group talk, live view (audio) and sound recognition, and installs from the board's own Vibe Mode by entering a code. The Xmini C3 is a small board with a monochrome screen and one button; it has AI chat, device intercom, WeChat calls and group talk. Full comparison: [what each board can do](docs/开发板/README.md#每块板能做什么).

| Board | Chip | Screen | Live view | Also has |
| --- | --- | --- | --- | --- |
| [LCKFB ShiZhanPai ESP32-S3](docs/开发板/立创实战派-S3.md) | ESP32-S3 | 320×240 touch | Video and audio | AI vision, sound recognition |
| [M5Stack CoreS3-Lite](docs/开发板/M5Stack-CoreS3-Lite.md) | ESP32-S3 | 320×240 touch | Video and audio | Sound recognition |
| [Waveshare ESP32-P4 3.5"](docs/开发板/微雪-P4-3.5寸.md) | ESP32-P4 + C6 | 480×320 touch | Video and audio | Video calls, AI vision, sound recognition |
| [WT99P461-S1](docs/开发板/WT99P461-S1.md) | ESP32-P4 + C61 | 1024×600 touch | Video and audio | Video calls, AI vision, sound recognition |
| [GUITION JC1060F570C](docs/开发板/GUITION-JC1060F570C.md) | ESP32-S31 | 7" 1024×600 touch | Audio | On-screen character, sound recognition |
| [Waveshare ESP32-C6 AMOLED 1.8"](docs/开发板/微雪-C6-AMOLED-1.8寸.md) | ESP32-C6 | 368×448 AMOLED touch, portrait | Audio | Compact UI; AI chat and calls without external RAM; no wake word, chat starts from the round button on the home screen |
| [Espressif ESP-Mosaico](docs/开发板/乐鑫-ESP-Mosaico.md) | ESP32-S31 | 480×480 AMOLED touch | Audio | On-screen character, sound recognition; install from Vibe Mode with code `200373`, no computer needed |
| [Xmini C3](docs/开发板/Xmini-C3.md) | ESP32-C3 | 128×64 mono, one button | Audio | Doorbell mode |

Each board needs the firmware built for its exact model: boards with the same chip differ in screen, audio codec and wiring. If your board is not listed, check whether the [other firmware repository](#related-repositories) supports it, or port XiaoTai yourself with [the new-board guide](docs/新板接入.md).

<p align="center">
  <a href="docs/assets/home/lckfb-s3-device-front.webp"><img src="docs/assets/home/lckfb-s3-device-front.webp" alt="LCKFB ShiZhanPai S3 running XiaoTai" width="46%"></a>
  <a href="docs/assets/home/waveshare-p4-device-front.webp"><img src="docs/assets/home/waveshare-p4-device-front.webp" alt="Waveshare P4 running XiaoTai" width="43%"></a>
</p>

## Getting started

![Five steps: pick a board, flash, Wi-Fi, bind, talk](docs/assets/architecture/09-journey.png)

1. **Pick a board**: find your board in the table above and open its page for the USB port and firmware name.
2. **Flash**: open the [XiaoTai Web Flasher](https://xiaotai.chat/web-flasher/) in Chrome or Edge, connect the board, select your board and the latest version, and click 开始烧录 (Start). No software to install, no file to download first. Flashing a full image erases saved Wi-Fi and binding.
3. **Wi-Fi**: on your phone, join the `XiaoTai-XXXX` hotspot shown on the screen and enter your 2.4 GHz Wi-Fi. If the setup page does not pop up, open `http://192.168.6.1`.
4. **Bind**: enter the six-digit code shown on the screen in the [XiaoTai console](https://xiaotai.chat/devices) or the “小钛” WeChat mini program.
5. **Talk**: say “你好小钛”.

Step-by-step pictures are in [快速开始 (Quick start)](docs/快速开始.md); every feature is explained in [使用说明 (User guide)](docs/使用说明.md).

Online features need a network connection, binding and the XiaoTai cloud service; you do not need your own LLM API key for AI chat. This repository holds the device firmware only; examples of the cloud service, web console and mini program are in the [related repositories](#related-repositories).

## For developers

Install and activate ESP-IDF 6.0.3, then build a board with one command. The TiRTC calling library is an official prebuilt release; it is downloaded on the first build and checked against its SHA-256:

```bash
python scripts/build.py --list-boards        # list supported boards
python scripts/build.py lckfb/szpi-esp32s3   # build for LCKFB ShiZhanPai S3
```

From setting up the toolchain to seeing the boot log: [第一次编译 (First build)](docs/第一次编译.md). What is different about this repository:

| Practice | What it means | Details |
| --- | --- | --- |
| One source tree, many boards | Hardware lives in `board.json`, features in `product.json`; shared code has no branches on board names | [架构总览 (Architecture)](docs/架构总览.md) · [新板接入 (New board)](docs/新板接入.md) |
| See the UI without a board | One command runs the real product code on a PC and renders every page to an image; the screenshots here are made that way | [测试与诊断 (Testing)](docs/测试与诊断.md#在电脑上预览界面) |
| One serial command for full status | Over USB, type `status` to see network, platform, call links, current activity and memory (the Xmini C3 needs its `diagnostics` variant) | [AT 指令 (Serial commands)](docs/AT指令.md) |
| Skills for AI coding assistants | Ten playbooks under `.claude/skills/` cover building, porting a board, adding features and debugging. Claude Code loads them automatically; other assistants can read them as documents | [用 AI 助手开发 (AI-assisted development)](docs/用AI助手开发.md) |

```text
boards/             board packages: pins, peripherals, capabilities, partitions
products/           product manifests: which board, which apps and modules
apps/               apps: companion (chat, calls, intercom UI), door entry, alarm, voice terminal
sdk/                framework, engines, base modules (AI chat, calls, Wi-Fi setup, binding), drivers, UI themes
components/         TiRTC package registry and checks, shared components (fonts)
vendor/             Espressif components distributed with the source
partitions/         shared partition tables
scripts/            build, TiRTC download, packaging and checks
tests/              host tests and consistency checks
tools/              device automation (xt) and UI preview
.claude/skills/     skills for AI coding assistants
```

## Contributing

Show your board or ask for help in [Discussions](https://github.com/tangeai/xiaotai-esp32/discussions): flashing and setup questions go to Q&A, porting to a new board goes to “开发板适配 / Board Adaptation”.

Issues and pull requests are welcome. `main` is protected: branch from the latest `main`, open a PR, and it is squash-merged after the `test` check passes and review comments are resolved. Use the issue templates to report a bug or request a new board. Branch names, local checks and the release flow are in [参与开发 (Contributing)](CONTRIBUTING.md). Please follow the [Code of Conduct](CODE_OF_CONDUCT.md).

## Related repositories

| Repository | Contents |
| --- | --- |
| [tangeai/xiaotai](https://github.com/tangeai/xiaotai) | The other XiaoTai firmware repository, covering BK7258 and several other ESP32 boards. The two repositories support different boards; pick the one for your board |
| [tangeai/tirtc-server-example](https://github.com/tangeai/tirtc-server-example) | Examples of the cloud service, web console, mini program and a PC device simulator |

Each repository's README is authoritative for its supported boards and downloads.

## Security

- **Use it on a trusted network.** Service discovery and the HTTP interface on the local network are not encrypted; whether the MQTT connection to the cloud is encrypted depends on the address the server hands out.
- **Keep sensitive data private.** Do not post binding codes, Wi-Fi passwords, device keys or raw logs in public; mask them before sharing logs.
- **Report vulnerabilities privately**, not in a public issue. See [SECURITY.md](SECURITY.md).

## License

XiaoTai is open source under the [MIT](LICENSE) license. Third-party components, fonts and models are listed with their licenses in [THIRD_PARTY.md](THIRD_PARTY.md); image sources are in [SOURCES](docs/assets/home/SOURCES.md).
