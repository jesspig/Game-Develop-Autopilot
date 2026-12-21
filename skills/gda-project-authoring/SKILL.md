---
name: gda-project-authoring
description: "用 GDA 以节点方式搭建 Godot 场景、UI、角色和关卡，加节点、改资源、挂脚本、保存场景；从零做游戏、新建工程、搭界面时使用，以人类可读可维护可审查的形态交付。运行效果另行验证。"
---

# 修改工程内容

> **工具入口：** 本文 `gda` 指目标工程的 CLI 路径，不是 PATH 命令。先定目标工程：有 `--project` 时以它为准，否则从当前目录上溯含 `project.godot` 的工程根。目标工程有有效 `.gda/install.json` 时，Windows 用其 `.gda/bin/gda.exe`，macOS/Linux 用 `.gda/bin/gda`；安装损坏或缺失就提示修复，不自动安装、不改 PATH，也不回退或改用别的 CLI。多项目各用各自已装工程的入口；确实需要跨项目时，可用任一已安装 CLI 带 `--project` 指向另一个已装 GDA 且插件在跑的项目，目标项目必须自带安装与插件。核验版本与命令能力后再执行。


> **交付形态：** 以人类视角逐步搭建：先定节点树，再逐层创建节点、设置属性、挂上脚本；场景、UI、角色和关卡都落在节点上，脚本只承载行为，可调参数留在检查器里。最终让每一份代码、每一个逻辑、每一个节点都人类可读、可维护、可审查。

1. 用 `gda --version`、`gda commands --format json` 核实 `surface=composed`、`aliases=[]`。用 `gda driver list`、`gda driver status` 查后端。用 `gda --backend godot --project DIR get --scene . --property name` 核对工程与场景，多实例改用 `--id` 指定唯一实例。无场景根时先核对实例与工程信息。后续沿用同一目标。
2. 先按 [写前基线](references/read-before-write.md) 定位节点、旧值与引用方。用 `gda get --scene . --property --help` 查语法，用 `gda list --scene . --property name` 查现场成员。
3. 按 [改动类型](references/change-patterns.md) 写入并逐项读回。按契约逐步审阅后加 `--confirm`，包括资源与托管读取。`CONFIRMATION_REQUIRED` 且 `request_sent=false` 表示未发送，勿自动补确认。
4. 按 [计分栏示例](references/transaction-and-save.md) 逐层创建父子节点、设属性、挂脚本并保存；批量引用与撤销先核实状态。失败先核实已生效步骤。

默认 headless-first。报告目标、改动前后值、引用和落盘证据。清理本轮临时参数文件，标明未验证的运行效果。