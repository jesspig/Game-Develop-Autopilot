---
name: gda-game-jam-delivery
description: "用 GDA 限时交付 Godot 小游戏。用户要赶 Game Jam、砍功能保住可玩版本或在截止前收尾验收时使用。"
---

# 限时交付可玩版本

> **工具入口：** 本文 `gda` 指目标工程的 CLI 路径，不是 PATH 命令。先定目标工程：有 `--project` 时以它为准，否则从当前目录上溯含 `project.godot` 的工程根。目标工程有有效 `.gda/install.json` 时，Windows 用其 `.gda/bin/gda.exe`，macOS/Linux 用 `.gda/bin/gda`；安装损坏或缺失就提示修复，不自动安装、不改 PATH，也不回退或改用别的 CLI。多项目各用各自已装工程的入口；确实需要跨项目时，可用任一已安装 CLI 带 `--project` 指向另一个已装 GDA 且插件在跑的项目，目标项目必须自带安装与插件。核验版本与命令能力后再执行。


1. 先定截止时间、玩家目标、三条可观察的验收条件和不做项。按 [一局拾取游戏](references/scope-and-timebox.md) 安排构建、验证和裁剪顺序。
2. 用 `gda --version`、`gda commands --format json` 核对 `surface=composed`、`aliases=[]`。用 `gda driver list`、`gda driver status` 查后端。用 `gda --backend godot --project DIR get --scene . --property name` 核对工程与场景，多实例改用 `--id` 指定唯一实例。后续沿用同一目标。
3. 从只读基线开始，逐步审阅、按契约加 `--confirm`，写后读回。`CONFIRMATION_REQUIRED` 且 `request_sent=false` 表示未发送，勿自动补确认。
4. 默认 headless-first 跑通一局。仅在需要证明画面时取图。按 [交付报告](assets/delivery-report.template.md) 给出启动步骤、操作、实测、证据路径和缺口。缺运行证据就标未测。