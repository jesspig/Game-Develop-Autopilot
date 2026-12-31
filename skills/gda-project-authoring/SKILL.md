---
name: gda-project-authoring
description: "用 GDA 以节点方式搭建 Godot 场景、UI、角色和关卡，加节点、改资源、挂脚本、保存场景；从零做游戏、新建工程、搭界面时使用，以人类可读可维护可审查的形态交付。运行效果另行验证。"
---

# 修改工程内容

> **工具入口：** 本文 `gda` 指目标工程的 CLI 路径，不是 PATH 命令。从当前目录上溯含 `project.godot` 或 `ProjectSettings/ProjectVersion.txt` 的工程根；目标工程有有效 `.gda/install.json` 时，Windows 用其 `.gda/bin/gda.exe`，macOS/Linux 用其 `.gda/bin/gda`；安装损坏或缺失就提示修复，不自动安装、不改 PATH，也不回退或改用别的 CLI。多项目各用各自已装工程的入口。先按 `gda --help` 走三段式：选后端与实例、发现当前动作目录、再按目录校验执行。

> **交付形态：** 以人类视角逐步搭建：先定节点树，再逐层创建节点、设置属性、挂上脚本；场景、UI、角色和关卡都落在节点上，脚本只承载行为，可调参数留在检查器里。最终让每一份代码、每一个逻辑、每一个节点都人类可读、可维护、可审查。

1. 先 `gda --help`、`gda discover --instances` 核对环回登记，用 `--backend` 与 `--instance` 固定目标；再 `gda discover --format json` 核对目录根的 `cli_version` 与动作目录。目标不明时只做只读诊断。
2. 先按 [写前基线](references/read-before-write.md) 定位节点、旧值与引用方。用 `gda discover --action <name>` 或 `gda <action> --help` 查 `dimensions`、`input_schema` 与 `confirmation`，再按目录选只读动作读取现场。
3. 按 [改动类型](references/change-patterns.md) 用 `gda <action> --backend NAME --instance ID --<dimension> TARGET --args JSON --confirm` 写入并逐项读回。按目录确认门逐步审阅，`CONFIRMATION_REQUIRED` 且 `request_sent=false` 表示未发送，勿自动补确认。
4. 按 [计分栏示例](references/transaction-and-save.md) 逐层创建父子节点、设属性、挂脚本并保存；批量引用与撤销先核实状态。失败先核实已生效步骤。

默认 headless-first。报告目标、改动前后值、引用和落盘证据。清理本轮临时参数文件，标明未验证的运行效果。
