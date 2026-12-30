---
name: gda-command-composition
description: "构造 GDA 组合命令。问参数怎么拼、怎么查属性方法签名、怎么引用上一步结果、怎么裁剪输出、怎么等任务、怎么解析报错时使用。"
---

# 从目标拼出一条命令

> **工具入口：** 本文 `gda` 指目标工程的 CLI 路径，不是 PATH 命令。先定目标工程：有 `--project` 时以它为准，否则从当前目录上溯含 `project.godot` 的工程根。目标工程有有效 `.gda/install.json` 时，Windows 用其 `.gda/bin/gda.exe`，macOS/Linux 用 `.gda/bin/gda`；安装损坏或缺失就提示修复，不自动安装、不改 PATH，也不回退或改用别的 CLI。多项目各用各自已装工程的入口；确实需要跨项目时，可用任一已安装 CLI 带 `--project` 指向另一个已装 GDA 且插件在跑的项目，目标项目必须自带安装与插件。核验版本与命令能力后再执行。


先用 `gda --version` 核验 CLI，查 `gda commands --format json` 的 `data.surface` 是否为 `composed`。用 `gda driver status` 查默认后端。用 `--project` 选工程，多实例改用 `--id`。以下示例沿用已核实的编辑器实例。

## 例：查角色的可见性

1. 用 `gda --help` 选动词，`gda get --help` 查定位方式，`gda --scene --help` 查哪些动词支持场景路径。
2. 对已打开场景中的 `Actor`，用 `gda get --scene Actor --property --help` 查 `remaining_required`、`next_flags` 和 `confirm`。可在未填完的命令末尾加 `--help`，不会执行该操作。
3. 用 `gda list --scene Actor --property visible` 查实际类型，再用 `gda get --scene Actor --property visible` 读值。检查 `ok`、`data.ok` 和 `data.value`，布尔值 `false` 也可表示成功读到隐藏状态。

## 按问题深入

- 不知道成员或参数类型时，按[类与实例反射](references/discovery-and-reflection.md)核对 `data.capabilities`。每步只选一个定位维度和至多一个成员。
- 要把可见性同步给另一节点，按[参数与批量引用](references/construction-and-args.md)构造 JSONL。除 `get/list/tree` 外的组合动词和所有 `--resource`、`--managed` 访问都需逐步审阅，获准后逐行加 `--confirm`。
- 收到任务号、输出截断或报错时，按[等待与失败分类](references/failure-and-long-tasks.md)查原任务和已执行步骤。写后另发查询核对目标，不盲重发。