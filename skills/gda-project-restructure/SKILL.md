---
name: gda-project-restructure
description: "把 AI 用纯脚本生成的 Godot 项目重组为人类可读结构；场景由脚本在运行时搭起、节点树被代码掩盖、需要人工审查维护时使用；以节点与资源落地，脚本只承载行为。"
---

# 把纯脚本项目重组为人类可读结构

> **工具入口：** 本文 `gda` 指目标工程的 CLI 路径，不是 PATH 命令。先定目标工程：有 `--project` 时以它为准，否则从当前目录上溯含 `project.godot` 的工程根。目标工程有有效 `.gda/install.json` 时，Windows 用其 `.gda/bin/gda.exe`，macOS/Linux 用 `.gda/bin/gda`；安装损坏或缺失就提示修复，不自动安装、不改 PATH，也不回退或改用别的 CLI。多项目各用各自已装工程的入口；确实需要跨项目时，可用任一已安装 CLI 带 `--project` 指向另一个已装 GDA 且插件在跑的项目，目标项目必须自带安装与插件。核验版本与命令能力后再执行。

> **目标形态：** 场景树一眼可读出层级与职责，节点和资源的初值在检查器里可看可改；脚本只承载行为，不在运行时搭出整套界面、角色或关卡。重组后人类能直接接手维护，不必先读懂生成脚本。

1. 用 `gda --version`、`gda commands --format json` 核实 `surface=composed`、`aliases=[]`。用 `gda driver list`、`gda driver status` 查后端。用 `gda --backend godot --project DIR get --scene . --property name` 核对工程与场景，多实例改用 `--id` 指定唯一实例。后续沿用同一目标。
2. 只读盘点：先查 `gda tree --args --help` 限幅，用 `gda tree --scene .` 看编辑态节点树，读生成脚本的入口与创建逻辑，按 [盘点与拆分](references/audit-and-split.md) 列出运行时生成的清单、对应节点结构和回滚基线。
3. 逐项落地：先查 `gda create --class CanvasLayer --args --help` 与 `gda save --args --help` 核对参数。按清单先建骨架、再搬初值、最后挂行为；按后置帮助逐项写入场景与资源，可调数值留在检查器。每步审阅后加 `--confirm`，写后读回。转换例见 [落地与验证](references/verify-and-handoff.md)。
4. 保持可玩：每落地一项就用项目已有方式跑一次，对照行为是否变化。失败先归类、读回已生效步骤，不整批重放。最后给出重组前后结构对照、未搬完项与人类接手点。

默认 headless-first。报告目标、改动前后结构、证据与未验证项。清理本轮临时参数文件。
