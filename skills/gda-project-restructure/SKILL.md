---
name: gda-project-restructure
description: "把 AI 用纯脚本生成的 Godot 项目重组为人类可读结构；场景由脚本在运行时搭起、节点树被代码掩盖、需要人工审查维护时使用；以节点与资源落地，脚本只承载行为。"
---

# 把纯脚本项目重组为人类可读结构

> **工具入口：** 本文 `gda` 指目标工程的 CLI 路径，不是 PATH 命令。从当前目录上溯含 `project.godot` 或 `ProjectSettings/ProjectVersion.txt` 的工程根；目标工程有有效 `.gda/install.json` 时，Windows 用其 `.gda/bin/gda.exe`，macOS/Linux 用其 `.gda/bin/gda`；安装损坏或缺失就提示修复，不自动安装、不改 PATH，也不回退或改用别的 CLI。多项目各用各自已装工程的入口。先按 `gda --help` 走三段式：选后端与实例、发现当前动作目录、再按目录校验执行。

> **目标形态：** 场景树一眼可读出层级与职责，节点和资源的初值在检查器里可看可改；脚本只承载行为，不在运行时搭出整套界面、角色或关卡。重组后人类能直接接手维护，不必先读懂生成脚本。

1. 先 `gda --help`、`gda discover --instances` 核对环回登记，用 `--backend` 与 `--instance` 固定目标；再 `gda discover --format json` 核对目录根的 `cli_version` 与动作目录。后续沿用同一目标，不缓存上轮目录。
2. 只读盘点：用 `gda discover --action <name>` 查树查询动作的 `input_schema`，按限幅参数看编辑态节点树，读生成脚本的入口与创建逻辑，按 [盘点与拆分](references/audit-and-split.md) 列出运行时生成的清单、对应节点结构和回滚基线。
3. 逐项落地：按清单先建骨架、再搬初值、最后挂行为；每项先用 `gda <action> --help` 核对 `dimensions`、`input_schema` 与 `confirmation`，再用 `gda <action> --backend NAME --instance ID --<dimension> TARGET --args JSON --confirm` 写入并读回。转换例见 [落地与验证](references/verify-and-handoff.md)。
4. 保持可玩：每落地一项就用项目已有方式跑一次，对照行为是否变化。失败先归类、读回已生效步骤，不整批重放。最后给出重组前后结构对照、未搬完项与人类接手点。

默认 headless-first。报告目标、改动前后结构、证据与未验证项。清理本轮临时参数文件。
