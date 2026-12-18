---
name: gda-command-composition
description: "构造 GDA 原生组合命令。问“参数怎么拼”“怎么查签名”“怎样批量引用上一步”、裁剪输出、等待任务或解析报错时使用。"
---

# 从目标拼出一条命令

> **工具入口：** 下文 `gda` 是已解析的 CLI 可执行文件路径，不保证在 PATH 中。先按目标工程确定入口：有 `--project` 时以指定工程为准，否则从当前目录查找含 `project.godot` 的工程根。目标工程有有效 `.gda/install.json` 时，Windows 用该项目的 `.gda/bin/gda.exe`，macOS/Linux 用 `.gda/bin/gda`；项目级安装损坏或缺失时提示修复，禁止回退全局。无项目级安装才使用 PATH 上的全局 `gda`；两者都没有就报告未安装，不自动安装或修改 PATH。全局技能进入项目级工程时同样优先用项目 CLI；项目内 CLI 不操作其他工程。核验版本与命令能力后再执行。


先用 `gda --version` 核验 CLI，查 `gda commands --format json` 的 `data.surface` 是否为 `composed`。用 `gda driver status` 查默认后端。用 `--project` 选工程，多实例改用 `--id`。以下示例沿用已核实的编辑器实例。

## 例：查角色的可见性

1. 用 `gda --help` 选动词，`gda get --help` 查定位方式，`gda --scene --help` 查哪些动词支持场景路径。
2. 对已打开场景中的 `Actor`，用 `gda get --scene Actor --property --help` 查 `remaining_required`、`next_flags` 和 `confirm`。可在未填完的命令末尾加 `--help`，不会执行该操作。
3. 用 `gda list --scene Actor --property visible` 查实际类型，再用 `gda get --scene Actor --property visible` 读值。检查 `ok`、`data.ok` 和 `data.value`，布尔值 `false` 也可表示成功读到隐藏状态。

## 按问题深入

- 不知道成员或参数类型时，按[类与实例反射](references/discovery-and-reflection.md)核对 `data.capabilities`。每步只选一个定位维度和至多一个成员。
- 要把可见性同步给另一节点，按[参数与批量引用](references/construction-and-args.md)构造 JSONL。除 `get/list/tree` 外的组合动词和所有 `--resource`、`--managed` 访问都需逐步审阅，获准后逐行加 `--confirm`。
- 收到任务号、输出截断或报错时，按[等待与失败分类](references/failure-and-long-tasks.md)查原任务和已执行步骤。写后另发查询核对目标，不盲重发。