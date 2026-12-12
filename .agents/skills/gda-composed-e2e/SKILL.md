---
name: gda-composed-e2e
description: "规划 GDA 组合式端到端覆盖；“e2e 怎么测”“覆盖矩阵”“验收覆盖”时使用；用动词×维度×能力×安全×组合链矩阵，不用全工具目录数。"
---

# 组合式 E2E 覆盖

废弃“总数/总量/全工具目录覆盖”口径。覆盖对象是可观察的组合行为，不是目录条目数量。

## 覆盖矩阵

对每个用例记录六列：

| 列 | 含义 |
| --- | --- |
| 动词 | `get/set/list/call/signal/tree/resource/file/exec/txn/watch` 之一 |
| 定位维度 | `--scene`、`--resource`、`--object-id`、`--class` 等现场契约维度 |
| 能力路径 | 反射发现、直接组合、通用 `call` 逃生口、诊断 `--docs` |
| 安全分支 | 只读、确认门、`confirmation_required`、幂等、回滚、取消读回 |
| 组合链 | 发现 → 写入 → read-back、写 → 运行 → 停 → 再读、计时器 → watch → 读回 |
| headless-first | 默认 headless；视觉取证单列并说明必要性 |

## 执行流程

1. `gda --version`、`gda commands --format json` 校验 `surface=composed`、`aliases=[]`。
2. `gda driver list/describe/status/use` 固定 `--backend godot`。
3. 按矩阵逐格执行；每格记录期望状态与实际 read-back。
4. 失败按 usage/environment/confirmation/business/unknown 分类；`request_sent=false` 不视为已执行。
5. 大输出裁剪、只读动词读回；GUI 仅在视觉取证格启动。
6. 汇总覆盖矩阵结论与缺口，不写总工具数。

## 验收

- 每个声明的格子都有可复核证据；
- 高风险格有确认门与 read-back；
- 读回格必须有读回证据；
- 未覆盖格写明原因，不用数量口径掩盖。

矩阵模板见 [matrix-selection.md](references/matrix-selection.md)。
