# Xmini C3 用的 TiRTC 库

只有 `xmini/c3-v3` 这块板的产品选用它，在 [`packages.json`](../../packages.json) 里是 6.0 线的 `xmini-mini`。

## 是什么

| 项 | 值 |
| --- | --- |
| 版本 | TiRTC 2.5.0 Mini（契约里记作 `2.5.0-mini-idf6-validation`） |
| 编译它的 ESP-IDF | 6.0.2，提交 `7101770dc6db2667b3c477cc31365dd1acd6db4e` |
| 工具链 | `esp-15.2.0_20251204`（GCC 15.2.0） |
| 目标 | ELF32 RISC-V，RVC，软浮点 ABI |
| 库、头文件和配置的哈希 | [lib/contract.json](lib/contract.json) |

库在 [`lib/`](lib/)，头文件在 [`include/tirtc/`](include/tirtc/)。它不在 TiRTC 发布站上，构建时直接用仓库里的这一份，不下载。

## 用它的产品要守的约定

- 只在 ESP-IDF 6.0.2 上构建。头文件、库的哈希、工具链和 FreeRTOS 对象的尺寸在构建时逐项核对，对不上就停下。
- TLS 用应用里的 Mbed TLS：契约记着这个库编译时的 Mbed TLS 配置，应用的配置要和它完全一致，构建时逐项核对。
- 等待中和在途的命令一共最多占 16384 字节（契约的 `xmini_contract`），超出时这一条失败。
