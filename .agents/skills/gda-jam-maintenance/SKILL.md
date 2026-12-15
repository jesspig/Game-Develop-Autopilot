---
name: gda-jam-maintenance
description: "维护仓库内 game jam/e2e 演练资产与固定任务书；“设计演练”“更新沙盒任务书”时使用；不处理用户限时交付。"
---

# Jam 资产维护

本册维护仓库内演练资产，不替代用户侧限时交付技能。目标是让演练可重复、可判定、无历史数量包袱。

## 维护对象

- 固定任务书：目标、约束、验收条件、非目标。
- 沙盒：由 jam 命令 `e2e` 动作生成与重置（`--reset` 整目录重建，非 e2e 元数据拒绝覆盖）；一次性产物不进仓库。
- 组合任务：维度见 gda-composed-e2e 矩阵。
- 报告模板：结论、证据路径、失败分类、未覆盖原因。

## 更新流程

1. 确认任务目标与边界，不追求全工具目录覆盖；按组合矩阵挑任务，确保 headless-first，视觉取证单列。
2. 写清每步的只读基线与 read-back 条件。
3. 高风险步骤写明确认门、`request_sent=false` 处理与取消阶段读回。
4. 演练后只更新可复用资产；e2e 报告与证据写 `.handoff/e2e-report/<YYYY-MM-DD-HH-MM>/` 容器（`.handoff/.gitignore` 缺失时创建且内容恒为 `*`），不写临时目录。

## 硬规则

- 不使用“覆盖全部工具”“总数/总量”作验收口径，不写死工具数量或版本窗口。
- 结果以只读动词读回为准，未读回不写通过。
- 任务书变更要同步验收清单，但只改授权的文档范围。

细则见 [combination-task-authoring.md](references/combination-task-authoring.md) 与 [task-brief-and-sandbox.md](references/task-brief-and-sandbox.md)。
