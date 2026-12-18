---
name: gda-game-jam-delivery
description: "用 GDA 限时交付 Godot 小游戏。用户要赶 Game Jam、砍功能保住可玩版本或在截止前收尾验收时使用。"
---

# 限时交付可玩版本

1. 先定截止时间、玩家目标、三条可观察的验收条件和不做项。按 [一局拾取游戏](references/scope-and-timebox.md) 安排构建、验证和裁剪顺序。
2. 用 `gda --version`、`gda commands --format json` 核对 `surface=composed`、`aliases=[]`。用 `gda driver list`、`gda driver status` 查后端。用 `gda --backend godot --project DIR get --scene . --property name` 核对工程与场景，多实例改用 `--id` 指定唯一实例。后续沿用同一目标。
3. 从只读基线开始，逐步审阅、按契约加 `--confirm`，写后读回。`CONFIRMATION_REQUIRED` 且 `request_sent=false` 表示未发送，勿自动补确认。
4. 默认 headless-first 跑通一局。仅在需要证明画面时取图。按 [交付报告](assets/delivery-report.template.md) 给出启动步骤、操作、实测、证据路径和缺口。缺运行证据就标未测。
