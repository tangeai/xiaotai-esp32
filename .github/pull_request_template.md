## 改了什么

说明解决的问题和改动的范围，会影响哪些开发板和功能。

关联 Issue：Closes #

- [ ] 从最新的 `main` 建的短期分支，目标分支是 `main`
- [ ] 这个 PR 只做一件事（一个功能、一个修复或一组文档）

## 测试

- [ ] 改行为或修缺陷时，加了能复现问题的测试，确认改之前失败、改之后通过
- [ ] 跑过 `sdk_selection.py --check --strict`、`check_sdk_layers.py`、`check_structure.py` 和 `tests/sdk/run.py`
- [ ] 跑过受影响产品的 `tests/sdk/product/run.py --product <产品>`
- [ ] 编译过受影响的开发板

没有加测试时，说明原因，并写出覆盖这次改动的现有测试：

<!-- 例如：只改了文档；现有的 xxx 测试已经覆盖这段行为。 -->

## 实板验证

涉及驱动、音视频、网络时，写清开发板型号、固件对应的提交、测试的方向（设备发出还是设备收到）和结果。还没上板时写“待实板验证”。

## 文档和兼容性

- [ ] 对外文档、`CHANGELOG.md` 和代码一致
- [ ] 板包名、产品名和发布文件名不变，或者已经写清怎么迁移

规则见[参与开发](https://github.com/tangeai/xiaotai-esp32/blob/main/CONTRIBUTING.md)。
