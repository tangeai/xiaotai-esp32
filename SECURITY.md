# 安全说明 / Security Policy

[中文](#中文) · [English](#english)

## 中文

### 支持的版本

安全修复进入 `main`，随下一个版本发布。请先确认问题在[最新的正式版](https://github.com/tangeai/xiaotai-esp32/releases/latest)或 `main` 上仍然存在。

### 怎么报告

**请不要在公开的 Issue、Discussions 里报告安全漏洞。** 在本仓库的 Security 页点“Report a vulnerability”，或者直接打开[私下报告](https://github.com/tangeai/xiaotai-esp32/security/advisories/new)，只有你和维护者能看到。

请尽量写清：

- 开发板型号、固件版本（下载的固件文件名开头，例如 `v0.5.3`）或源码提交；
- 问题出在哪里：配网、绑定、局域网接口、和云端的连接、通话、串口指令等；
- 复现步骤，需要什么条件（同一局域网、接触到设备、知道某个信息等）；
- 可能造成的影响。

贴日志前先遮住验证码、Wi-Fi 密码和设备密钥。

### 之后会怎样

维护者会在私下报告里回复，确认问题、商量修复，修好后发布新版本，并在征得你同意后在发布说明里致谢。问题出在云端服务、网页控制台或小程序时，也可以从这里报告，我们会转给对应的团队。

### 使用时的注意

- 在可信的网络里使用：设备在局域网里的服务发现和 HTTP 接口不加密；和云端的 MQTT 连接是否加密，由服务端下发的地址决定。
- 验证码、Wi-Fi 密码、设备密钥和没有处理过的原始日志不要发到公开场合。

## English

### Supported versions

Security fixes land on `main` and ship with the next release. Please check that the issue still exists on the [latest release](https://github.com/tangeai/xiaotai-esp32/releases/latest) or on `main`.

### Reporting a vulnerability

**Please do not report security vulnerabilities in public issues or Discussions.** Use “Report a vulnerability” on this repository's Security tab, or open a [private report](https://github.com/tangeai/xiaotai-esp32/security/advisories/new) directly; only you and the maintainers can see it.

Please include, as far as you can:

- the board model and the firmware version (the start of the firmware file name, for example `v0.5.3`) or source commit;
- where the problem is: Wi-Fi setup, binding, local network interfaces, the cloud connection, calls, serial commands and so on;
- steps to reproduce and what an attacker needs (same local network, physical access, some piece of information, …);
- the possible impact.

Mask binding codes, Wi-Fi passwords and device keys before attaching logs.

### What happens next

Maintainers reply in the private report, confirm the issue, agree on a fix, publish a new release, and with your permission credit you in the release notes. Issues in the cloud service, web console or mini program can be reported here too; we forward them to the team responsible.

### Using XiaoTai safely

- Use it on a trusted network: service discovery and the HTTP interface on the local network are not encrypted; whether the MQTT connection to the cloud is encrypted depends on the address the server hands out.
- Do not post binding codes, Wi-Fi passwords, device keys or raw logs in public.
