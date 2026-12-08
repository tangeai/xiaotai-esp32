# 参与开发

欢迎修问题、补测试、适配新开发板。这份说明讲在这个仓库里怎么提问题、建分支、提 PR（Pull Request，合并请求）和合并。

## 先开 Issue

| 想做什么 | 从哪里开始 |
| --- | --- |
| 报告缺陷 | 用「问题反馈」模板开 Issue，写清开发板、固件版本、操作步骤和串口日志 |
| 支持一块新开发板 | 用「新开发板适配登记」模板开 Issue；想自己适配，按[新板接入](docs/新板接入.md)做，过程中可以到 Discussions 的「开发板适配」分类交流 |
| 烧录、配网、使用上的问题 | 先看[常见问题](docs/常见问题.md)，再到 [Discussions](https://github.com/tangeai/xiaotai-esp32/discussions) 的 Q&A 分类发帖 |
| 新功能、改接口、改目录这类较大的改动 | 先开 Issue 说明想法，商量好再动手，免得做完对不上 |

贴日志前先遮住验证码、Wi-Fi 密码和设备密钥。

参与讨论和贡献请遵守[行为准则](CODE_OF_CONDUCT.md)。发现安全漏洞不要开公开的 Issue，按[安全说明](SECURITY.md)私下报告。

## 分支和 PR

`main` 是唯一的长期分支，受保护：不能直接推送，只能通过 PR 合入。

1. **建分支**：从最新的 `main` 建一个短期分支，一个分支只做一件事。名字按用途起：

   | 用途 | 分支名 |
   | --- | --- |
   | 新功能 | `feat/<主题>` |
   | 修复 | `fix/<主题>` |
   | 文档 | `docs/<主题>` |
   | 维护、依赖、发布 | `chore/<主题>` |

   有写权限时：

   ```bash
   git fetch origin
   git switch -c fix/camera-rotation origin/main
   ```

   没有写权限时，先 Fork 这个仓库，把它加成 `upstream`，从 `upstream/main` 建分支，推到自己的 Fork：

   ```bash
   git remote add upstream https://github.com/tangeai/xiaotai-esp32.git
   git fetch upstream
   git switch -c fix/camera-rotation upstream/main
   ```

2. **改代码、补测试**：改行为或修缺陷时，先加一个能复现问题的测试，确认改之前失败、改之后通过。
3. **提 PR**：目标分支是 `main`，按模板填写：解决什么问题、关联的 Issue（写 `Closes #编号`，合并后 Issue 自动关闭）、影响哪些开发板、跑了哪些测试、实板上验证了什么。
4. **审查和合并**：
   - 自动检查 `test` 通过以后才能合并；`main` 有新提交时，先把分支更新到最新。
   - 审查意见都要回应并标记解决。
   - 合并方式只有 Squash（压成一个提交），合并后分支自动删除。
   - 合并由维护者操作。
5. **下一件事**：从最新的 `main` 重新建分支，不在已合并的分支上接着改。

## 提交前自己先查

```bash
python3 -B scripts/sdk_selection.py --check --strict   # 产品选型和模块清单一致
python3 -B scripts/check_sdk_layers.py                 # 分层规则
python3 -B scripts/check_structure.py                  # 目录结构
python3 -B tests/sdk/run.py                            # SDK 组件和板包的主机测试（Linux 或 WSL）
```

改了某块板或某款产品用到的代码，再算出受影响的产品，跑它们的产品测试并编译对应的板：

```bash
python scripts/check_change_impact.py --files <改动的文件>
python3 -B tests/sdk/product/run.py --product <受影响的产品>
python scripts/build.py <板>
```

产品测试里的内存账本（`ledger_*`）按每款产品的内存目标核对，超出目标时测试失败，并列出每一项占了多少。PR 检查用 `--ledger-report-only` 跑：超出目标只写在日志里，不挡合并。你的改动让账本里的数字变大时，在 PR 里写明多了多少、为什么。

涉及驱动、音视频、网络时，在 PR 里写清实板验证：开发板型号、固件对应的提交、测试的方向（设备发出还是设备收到）和结果。还没上板时写“待实板验证”。

测试和工具的详细用法见[测试与诊断](docs/测试与诊断.md)。

## 代码和文档的约定

- 硬件写在板包（`boards/`），功能写在产品清单（`products/`）。共享代码里不按板名写分支，见[架构总览](docs/架构总览.md)。
- 接新板时，板包要提供哪些能力、怎么验证，见[新板接入](docs/新板接入.md)。
- 日志按[日志规范](docs/日志规范.md)写。
- 对外的行为、接口或依赖有变化时，在 `CHANGELOG.md` 最上面没发布的版本里加一条。
- 不提交编译产物、本机路径、设备号、Wi-Fi 密码和设备密钥。

## 发布

发布由维护者做，也走 PR：

1. 先发预发布版 `vX.Y.Z-rc.N`（GitHub 上标为预发布）给测试，有问题就修好再出 `rc.N+1`。
2. 测试通过后，代码不变，只改版本号和 `CHANGELOG.md`，发正式版 `vX.Y.Z`。
3. 版本号的改动也走 `chore/release-vX.Y.Z` 分支和 PR。合并以后，在 `main` 上的合并提交打 tag。
4. 已发布的 tag 和附件不改、不删。

打包和附件规则见[发布打包](docs/发布打包.md)。

## 许可

提交的代码和文档按 [MIT](LICENSE) 许可发布。引入第三方代码、字体或素材时保留原许可，并登记到 [THIRD_PARTY.md](THIRD_PARTY.md)。
