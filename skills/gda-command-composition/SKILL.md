---
name: gda-command-composition
description: "构造 GDA 原生组合命令。问“参数怎么拼”“怎么查签名”“怎样批量引用上一步”、裁剪输出、等待任务或解析报错时使用。"
---

# 从目标拼出一条命令

先用 `gda --version` 核验 CLI，查 `gda commands --format json` 的 `data.surface` 是否为 `composed`。用 `gda driver status` 查默认后端。用 `--project` 选工程，多实例改用 `--id`。以下示例沿用已核实的编辑器实例。

## 例：查角色的可见性

1. 用 `gda --help` 选动词，`gda get --help` 查定位方式，`gda --scene --help` 查哪些动词支持场景路径。
2. 对已打开场景中的 `Actor`，用 `gda get --scene Actor --property --help` 查 `remaining_required`、`next_flags` 和 `confirm`。可在未填完的命令末尾加 `--help`，不会执行该操作。
3. 用 `gda list --scene Actor --property visible` 查实际类型，再用 `gda get --scene Actor --property visible` 读值。检查 `ok`、`data.ok` 和 `data.value`，布尔值 `false` 也可表示成功读到隐藏状态。

## 按问题深入

- 不知道成员或参数类型时，按[类与实例反射](references/discovery-and-reflection.md)核对 `data.capabilities`。每步只选一个定位维度和至多一个成员。
- 要把可见性同步给另一节点，按[参数与批量引用](references/construction-and-args.md)构造 JSONL。除 `get/list/tree` 外的组合动词和所有 `--resource`、`--managed` 访问都需逐步审阅，获准后逐行加 `--confirm`。
- 收到任务号、输出截断或报错时，按[等待与失败分类](references/failure-and-long-tasks.md)查原任务和已执行步骤。写后另发查询核对目标，不盲重发。
