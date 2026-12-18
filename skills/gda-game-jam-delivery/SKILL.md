---
name: gda-game-jam-delivery
description: "用 GDA 限时交付 Godot 小游戏。用户要赶 Game Jam、砍功能保住可玩版本或在截止前收尾验收时使用。"
---

# 限时交付可玩版本

> **工具入口：** 下文 `gda` 是已解析的 CLI 可执行文件路径，不保证在 PATH 中。先按目标工程确定入口：有 `--project` 时以指定工程为准，否则从当前目录查找含 `project.godot` 的工程根。目标工程有有效 `.gda/install.json` 时，Windows 用该项目的 `.gda/bin/gda.exe`，macOS/Linux 用 `.gda/bin/gda`；项目级安装损坏或缺失时提示修复，禁止回退全局。无项目级安装才使用 PATH 上的全局 `gda`；两者都没有就报告未安装，不自动安装或修改 PATH。全局技能进入项目级工程时同样优先用项目 CLI；项目内 CLI 不操作其他工程。核验版本与命令能力后再执行。


1. 先定截止时间、玩家目标、三条可观察的验收条件和不做项。按 [一局拾取游戏](references/scope-and-timebox.md) 安排构建、验证和裁剪顺序。
2. 用 `gda --version`、`gda commands --format json` 核对 `surface=composed`、`aliases=[]`。用 `gda driver list`、`gda driver status` 查后端。用 `gda --backend godot --project DIR get --scene . --property name` 核对工程与场景，多实例改用 `--id` 指定唯一实例。后续沿用同一目标。
3. 从只读基线开始，逐步审阅、按契约加 `--confirm`，写后读回。`CONFIRMATION_REQUIRED` 且 `request_sent=false` 表示未发送，勿自动补确认。
4. 默认 headless-first 跑通一局。仅在需要证明画面时取图。按 [交付报告](assets/delivery-report.template.md) 给出启动步骤、操作、实测、证据路径和缺口。缺运行证据就标未测。