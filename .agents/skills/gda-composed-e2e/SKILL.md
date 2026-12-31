---
name: gda-composed-e2e
description: "对 GDA 做组合式端到端测试、实机找问题或同题回归。用小游戏开发复现工具问题，只测和取证，分析与修复另开会话。"
---

# 用小游戏实测 GDA

只问覆盖方案时给出[试玩用例](references/matrix-selection.md)，不启动环境。执行时使用独立测试会话，先写预期再动手。

1. 先按[交接规则](references/coverage-report.md)留出证据目录，再按[开局与读回](references/evidence-and-readback.md)准备本轮沙盒，核对题面、构建和目标实例。
2. 只用 GDA 通用调用与目录驱动组合程序开发可玩的 Demo。按试玩用例建场景、写玩法、保存重开、改一轮需求，再从玩家入口完整试玩。
3. 遇到偏差保留现场，暂停依赖它的步骤，继续独立用例。填写[实测报告](./assets/coverage-report.template.md)。

记录实际观察到的现象，偶发问题也保留首次证据。不要查实现推断原因、改被测工具、绕过失败步骤或放宽预期。把证据交给另一会话分析或修复。
