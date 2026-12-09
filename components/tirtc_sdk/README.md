# TiRTC SDK

小钛的音视频通话用 TiRTC SDK。仓库里**不放 TiRTC 官方包的库文件**（Xmini C3 用的那一份除外，见下面“当前用的包”），只放三样东西：

| 文件 | 是什么 |
| --- | --- |
| [packages.json](packages.json) | 每条 ESP-IDF 版本线、每种芯片用哪个包：在 TiRTC 发布站上的路径、版本和包的 SHA-256；每条线的 `origin` 写明包是不是已经在发布站上 |
| `contracts/<版本线>/<芯片>.json` | 构建契约：库和头文件的哈希、编译它的 ESP-IDF 与工具链、libc、FreeRTOS 类型大小、加密依赖、S3 上的硬件原子指令数 |
| `include/tirtc/` | 官方 2.6.3 的头文件，各条线的包头文件逐字节相同（6.1 线 C6 包的 `tgtrp.h` 除外，见下面“当前用的包”）；主机测试用它编译，固件构建用包里自带的那份 |

库文件在第一次编译时由 [`scripts/fetch_tirtc.py`](../../scripts/fetch_tirtc.py) 从 [TiRTC 官方发布站](https://repo-sdk.tange-ai.com/service/rest/repository/browse/tirtc-sdks/releases/)下载，核对 SHA-256 后解压到 `packages/<包名>/`（这个目录不进 Git）。官方包原样使用，不改、不重编。

## 当前用的包

| 版本线 | 芯片 | TiRTC | 编译它的 ESP-IDF | 用在 |
| --- | --- | --- | --- | --- |
| 6.0（默认） | ESP32-S3 | 2.6.3 | 6.0.3 | 立创实战派 S3、CoreS3-Lite |
| 6.0（默认） | ESP32-P4 | 2.6.3 | 6.0.3 | 微雪 P4、WT99 |
| 6.0（默认） | ESP32-C3 | 2.5.0 Mini（仓库里自带） | 6.0.2 | Xmini C3 |
| 5.5（可选） | ESP32-S3 | 2.6.3 | 5.5.4（用在 5.5.5 上） | 立创实战派 S3、CoreS3-Lite |
| 5.5（可选） | ESP32-P4 | 2.6.3 | 5.5.4（用在 5.5.5 上） | 微雪 P4、WT99 |
| 6.1（发布固件用） | ESP32-S3 | 2.6.3 | 6.1.0 | 立创实战派 S3、CoreS3-Lite |
| 6.1（发布固件用） | ESP32-P4 | 2.6.3 | 6.1.0 | 微雪 P4、WT99 |
| 6.1（发布固件用） | ESP32-S31 | 2.6.3 | 6.1.0 | GUITION JC1060F570C |
| 6.1（发布固件用） | ESP32-C6 | 2.6.3（小内存版） | 6.1.0 | 微雪 C6 AMOLED |

Xmini C3 用的 2.5.0 Mini 库不在发布站上，放在仓库的 [`variants/xmini/`](variants/xmini/)（库、头文件和契约），构建时直接用，不下载；它按 ESP-IDF 6.0.2 编译，这款产品也只在 6.0.2 上构建。

ESP32-C6 没有外部内存，6.1 线的 C6 包是 2.6.3 的小内存版：每个连接的表更小、音频发送历史 24 帧，并多了设线程栈的接口 `tgtrp_set_thread_stack_size`，所以它的 `tgtrp.h` 比 `include/tirtc/` 里的多一个函数。`packages.json` 在这个包的条目里用 `headers_differ` 写明哪个头文件不同、为什么；构建核对包里自带的那份，主机测试只核对其余头文件和 `include/tirtc/` 逐字节相同。

6.1 线的四份包都是用发布工程自己的打包流程在本机编出的（契约的 `origin` 为 `local-build`），还不在发布站上，要先从本地目录安装：`python scripts/fetch_tirtc.py --line 6.1 --from <放 .tgz 的目录>`。手里没有这几份包时，`--idf 6.1` 会停在这一步并写明缺哪个包；6.0 和 5.5 两条线照常自动下载，日常开发用默认的 6.0 线。只有 6.1 线的 GUITION JC1060F570C 和微雪 C6 AMOLED 用发布的固件。

```bash
python scripts/build.py --list-idf      # 每条线、每个产品选中的包和版本
python scripts/fetch_tirtc.py --all     # 预先准备各线的包；不在发布站上的线要带 --from
```

产品默认用本芯片的通用包；`product.json` 的 `tirtc` 字段可以为某条线指定别的包名。构建入口按产品和版本线选出包，把 `<版本线>/<包名>` 传给 CMake；CMake 只负责核对，不自己挑选。

## 构建时核对什么

| 契约字段 | 核对内容 |
| --- | --- |
| `sha256`、`headers` | 库和每个头文件是不是契约记下的那一份 |
| `idf_version`、`compiler_version`、`toolchain_release` | 当前 ESP-IDF 版本、编译器版本和工具链发布号必须一致 |
| `libc_config` | 6.0、6.1 线 S3 和 S31 包用 picolibc，P4 和 C6 包用 newlib；5.5 线都用 newlib。产品配置会按这里补上 |
| `crypto_mode` | `bundled`：库自带加密（6.0、6.1 线），构建还会从库的符号确认它不调用 ESP-IDF 的 `mbedtls_*`/`psa_*`；`required`：库要用 ESP-IDF 的 DES 和硬件 SHA（5.5 线），这两项会写进配置 |
| `hardware_atomics` | ESP32-S3 库里 `s32c1i` 指令的条数。5.5 线的官方包有 5 条，构建会打印提示；6.0、6.1 线为 0 |
| `memory_config` | 包在 `manifest/build-contract.env` 里声明 `PSRAM=enabled` 时写 `CONFIG_SPIRAM=y`，任何芯片都一样：这样的库从外部 RAM 分配缓冲和任务栈，板子没开 PSRAM 时构建直接停下（只核对，不会替板子打开 PSRAM）。库里调用了 `heap_caps_*` 或 `*WithCaps` 却没写 `PSRAM=` 的包，生成契约时就被拒绝。6.0 线 P4 包的清单没写这一项，它现有的契约照旧 |
| `abi` | `StaticSemaphore_t`、`StaticTask_t`、`TickType_t`、`time_t` 的大小和对齐，编译时用静态断言核对 |
| `http_tls_backend` | 库里的 HTTP 客户端是否带 TLS。当前官方包都只支持 HTTP（服务地址统一用 `http://`） |

这张表说的是 `contracts/` 里 2.6.3 官方包的契约；Xmini C3 的 2.5.0 Mini 库另有一份契约，TLS 用应用里的 Mbed TLS，见 [variants/xmini/README.md](variants/xmini/README.md)。

任何一项对不上，构建立刻停下并说明是哪一项。

## 升级到新的 TiRTC 版本

1. 在发布站找到新版本各条线、各种芯片的包，记下路径和 `.tgz.sha256` 里的哈希，改 `packages.json` 的 `path`、`version`、`sha256`。
2. 下载并解压：`python scripts/fetch_tirtc.py --all`。这一步会因为契约还没更新而报“libTiRTC.a 与契约不符”，属正常。
3. 激活对应工具链（让 `xtensa-esp-elf-nm`、`riscv32-esp-elf-nm` 在 PATH 上），为每个包重新生成契约：

   ```bash
   python scripts/tirtc_contract.py --line 6.0 --target esp32s3 \
       --package components/tirtc_sdk/packages/<包名> --out components/tirtc_sdk/contracts/6.0/esp32s3.json
   ```

   契约里的每个值都从包里读出：哈希、包名里的 ESP-IDF 和工具链版本、`manifest/build-contract.env` 里的 libc 和类型大小、`nm` 看到的外部加密依赖、`objdump` 数出的原子指令。
4. 如果新包的头文件变了，把它复制到 `include/tirtc/`；对比新旧头文件，确认小钛用到的接口还在。
5. 新包要求的 ESP-IDF 版本变了时，同时改 `scripts/idf_environment.py` 的官方提交、`profiles/native-firmware/` 里各产品的 `idf_version`，以及依赖锁里的 `idf` 版本。
6. 跑 `python scripts/check_structure.py`、`python tests/test_fetch_tirtc.py`、`python tests/test_build_profiles.py`，再每款产品编一次，最后上板回归通话。
