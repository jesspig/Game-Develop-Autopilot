---
name: gda-runtime-verification
description: "用 GDA 验证 Godot 游戏运行行为和导出产物。排查启动报错、按键松开还在走、画面异常或核实修复效果时使用。"
---

# 验证游戏行为

> **工具入口：** 下文 `gda` 是已解析的 CLI 可执行文件路径，不保证在 PATH 中。先按目标工程确定入口：有 `--project` 时以指定工程为准，否则从当前目录查找含 `project.godot` 的工程根。目标工程有有效 `.gda/install.json` 时，Windows 用该项目的 `.gda/bin/gda.exe`，macOS/Linux 用 `.gda/bin/gda`；项目级安装损坏或缺失时提示修复，禁止回退全局。无项目级安装才使用 PATH 上的全局 `gda`；两者都没有就报告未安装，不自动安装或修改 PATH。全局技能进入项目级工程时同样优先用项目 CLI；项目内 CLI 不操作其他工程。核验版本与命令能力后再执行。


1. 用 `gda --version`、`gda commands --format json` 核对 `surface=composed`、`aliases=[]`。用 `gda driver list`、`gda driver status` 查后端。用 `gda --backend godot --project DIR get --scene . --property name` 核对工程与场景，多实例改用 `--id` 指定唯一实例。后续沿用同一目标。
2. 写下复现操作、预期变化和恢复条件。默认 headless-first，按 [检查输入释放](references/headless-runtime.md) 区分编辑器快照、游戏会话和请求结果。
3. 启停、注入输入、发信号或执行代码前，审阅目标、参数与副作用。按契约逐步加 `--confirm`。遇 `CONFIRMATION_REQUIRED` 且 `request_sent=false`，请求未发出，勿自动补确认。
4. 仅在验收依赖画面、布局或窗口行为时按 [视觉取证](references/visual-evidence.md) 打开窗口。异常、超时或导出验收读 [失败判读](references/runtime-failures.md)。

报告复现步骤、预期与实测差异、证据位置和未测项。停止后读回状态，避免重复启动。