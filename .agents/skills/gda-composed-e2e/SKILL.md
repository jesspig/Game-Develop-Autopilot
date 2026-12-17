---
name: gda-composed-e2e
description: "规划 GDA 组合式端到端覆盖；“e2e 怎么测”“覆盖矩阵”“验收覆盖”时使用；用动词×维度×能力×安全×组合链矩阵，不用全工具目录数。"
---

# 组合式 E2E 覆盖

废弃“总数/总量/全工具目录覆盖”口径。覆盖对象是可观察的组合行为，不是目录条目数量。

## 覆盖矩阵

六列为动词、定位维度、能力路径、安全分支、组合链、`headless-first`；动词枚举与维度以现场 `gda commands --format json` 为准，`surface`、别名等契约值以 `src/cli/app/composed_manifest.cpp` 为准，不在此复述。

## 执行流程

0. 环境重置：先按 [evidence-and-readback.md](references/evidence-and-readback.md) 的重置清单清空被测环境（停遗留实例与守护、重新部署本轮构建、恢复夹具基线并读回确认）再逐格执行；复测同样重置，只复用矩阵与判定标准，不复用环境。
1. 抽题生成：以 jam 的 `e2e` 动作重置沙盒并抽题后按其提示部署本轮构建，题面、约束与素材以沙盒内的 `GAMEJAM.md` 与 `jam.json` 为准；新轮次默认随机抽题并记录 draw_id 与 theme_id，复测同一轮次须在重置前先记下 theme_id，重置后以 `--theme` 同题重抽。
2. 只用 GDA 建游戏（命令面以 `gda commands --format json` 与 `src/cli/app/composed_manifest.cpp` 为准，固定 `--backend godot`）：全部工程写入经 GDA 原生组合计划完成，禁止直接改文件绕过；按矩阵逐格执行，每格记录期望状态与实际 read-back。
3. 交付验收：游戏须可运行并满足任务书验收清单，运行证据与读回证据不齐不记通过；矩阵覆盖按本轮实际触及的格子逐格登记。
4. 失败按 usage/environment/confirmation/business/unknown 分类；`request_sent=false` 不视为已执行。
5. 大输出裁剪、只读动词读回；GUI 仅在视觉取证格启动。
6. 汇总覆盖矩阵结论与缺口（跨轮次累积，不以单轮全矩阵为目标），不写总工具数；报告与本轮证据落盘于 `.handoff/e2e-report/<YYYY-MM-DD-HH-MM>/` 容器（`.handoff/.gitignore` 缺失时创建且内容恒为 `*`），生成后先路径读回再汇总。

## 验收

- 用 `gda --help` 和动词、参数帮助核对命令。单步和批量分开验证，覆盖前序结果引用、逐步确认与失败停步。
- 每个声明的格子都有可复核证据；高风险格有确认门与 read-back。
- 整游戏交付格以可运行成果为准：仅工具调用成功不算交付。
- 读回格必须有读回证据；未覆盖格写明原因，不用数量口径掩盖。

细则见 [matrix-selection.md](references/matrix-selection.md)、[evidence-and-readback.md](references/evidence-and-readback.md) 与 [coverage-report.md](references/coverage-report.md)。