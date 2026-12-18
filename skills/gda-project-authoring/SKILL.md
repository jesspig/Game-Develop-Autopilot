---
name: gda-project-authoring
description: "用 GDA 改 Godot 工程内容。搭场景、加节点、改资源、挂脚本或调项目设置时使用。运行效果另行验证。"
---

# 修改工程内容

> **工具入口：** 下文 `gda` 是已解析的 CLI 可执行文件路径，不保证在 PATH 中。先按目标工程确定入口：有 `--project` 时以指定工程为准，否则从当前目录查找含 `project.godot` 的工程根。目标工程有有效 `.gda/install.json` 时，Windows 用该项目的 `.gda/bin/gda.exe`，macOS/Linux 用 `.gda/bin/gda`；项目级安装损坏或缺失时提示修复，禁止回退全局。无项目级安装才使用 PATH 上的全局 `gda`；两者都没有就报告未安装，不自动安装或修改 PATH。全局技能进入项目级工程时同样优先用项目 CLI；项目内 CLI 不操作其他工程。核验版本与命令能力后再执行。


1. 用 `gda --version`、`gda commands --format json` 核实 `surface=composed`、`aliases=[]`。用 `gda driver list`、`gda driver status` 查后端。用 `gda --backend godot --project DIR get --scene . --property name` 核对工程与场景，多实例改用 `--id` 指定唯一实例。无场景根时先核对实例与工程信息。后续沿用同一目标。
2. 先按 [写前基线](references/read-before-write.md) 定位节点、旧值与引用方。用 `gda get --scene . --property --help` 查语法，用 `gda list --scene . --property name` 查现场成员。
3. 按 [改动类型](references/change-patterns.md) 写入并逐项读回。按契约逐步审阅后加 `--confirm`，包括资源与托管读取。`CONFIRMATION_REQUIRED` 且 `request_sent=false` 表示未发送，勿自动补确认。
4. 新建父子节点、批量引用、撤销或保存时读 [计分栏示例](references/transaction-and-save.md)。失败先核实已生效步骤。

默认 headless-first。报告目标、改动前后值、引用和落盘证据。清理本轮临时参数文件，标明未验证的运行效果。