---
name: gda-bootstrap
description: "核验 GDA CLI 与目标 Godot 工程，分派开发任务；首次配置、怀疑连错工程、不知该用哪册、确认实例与后端时使用。"
---

# 从哪个工程开始

> **工具入口：** 本文 `gda` 指目标工程的 CLI 路径，不是 PATH 命令。先定目标工程：有 `--project` 时以它为准，否则从当前目录上溯含 `project.godot` 的工程根。目标工程有有效 `.gda/install.json` 时，Windows 用其 `.gda/bin/gda.exe`，macOS/Linux 用 `.gda/bin/gda`；安装损坏或缺失就提示修复，不自动安装、不改 PATH，也不回退或改用别的 CLI。多项目各用各自已装工程的入口；确实需要跨项目时，可用任一已安装 CLI 带 `--project` 指向另一个已装 GDA 且插件在跑的项目，目标项目必须自带安装与插件。核验版本与命令能力后再执行。


1. 用 `gda --version` 和 `gda --help` 核验 CLI。查 `gda commands --format json`，要求 `data` 下有 `surface=composed`、`aliases=[]` 和 `capabilities`。不符就停止并报告。
2. 用 `gda driver list` 核对唯一后端，用 `gda driver describe godot` 查能力。`gda driver status` 只显示默认后端，可用 `--backend godot` 显式指定。
3. 选工程目录 `--project`、实例 `--id` 或已知端点 `--socket` 之一。多实例用 `--id`。已打开场景时，在目标工程执行 `gda --project . get --scene . --property name`，将返回的根节点名与目标场景对照。`meta` 可能只回显选择参数，不能单独证明连对了实例。目标不明时只做只读诊断。

## 按需求选册

| 用户要做什么 | 技能册 |
| --- | --- |
| 查属性签名、拼命令、引用上一步结果、解析报错 | `gda-command-composition` |
| 从零做游戏、新建 Godot 工程、搭场景/UI/角色/关卡、装配节点、挂脚本、保存场景或资源 | `gda-project-authoring` |
| 把 AI 用纯脚本生成的工程重组为人类可读的节点结构 | `gda-project-restructure` |
| 跑游戏、模拟输入、调试、截图或导出 | `gda-runtime-verification` |
| 删除、覆盖、执行代码或判断断线后能否重试 | `gda-safe-operations` |

高风险任务先判安全门，再回目标册。未匹配时报告缺口。遵循 headless-first，仅视觉取证时打开可见窗口并保留证据。

## 安装与卸载边界

- 只做项目级安装：在工程根把 CLI 装到 `.gda/bin/`、插件到 `addons/game-develop-autopilot/`、项目技能到 `.agents/skills/`；不提供全局安装选项，不改 PATH，不写用户目录，不替用户新建或切换工程。
- 安装后确认项目根 `.gitignore` 的 GDA 托管块存在，至少忽略 `/.gda/`、`/addons/game-develop-autopilot/`、安装临时/备份路径和 6 个 GDA 项目技能目录；缺失就补齐该块，保留用户原有条目，不改无关路径。GDA 自己不提交这些文件，是否提交 `.gitignore` 改动由用户决定。
- 卸载按工程逐个处理：停编辑器，先保存需要的日志——删 `.gda/` 会连同日志一起删除；再删插件、`.gda/`、项目 GDA 技能目录，并移除 `.gitignore` 的 GDA 托管块。

## 现场核对

- 逐层后置帮助 `gda get --help` → `gda --scene --help` → `gda get --scene --help`。用 `gda list --scene . --property name` 查实例属性。
- 用 `--args-file` 传复杂参数，按 `gda tree --args --help` 限制输出。`gda --batch` 从标准输入读 JSONL。除 `get/list/tree` 外的组合动词和所有 `--resource`、`--managed` 访问都须逐步获准并加 `--confirm`。
- `CONFIRMATION_REQUIRED` 且 `request_sent=false` 表示未发送。用法错查帮助，环境错查实例，执行失败或结果不明先独立读回，禁止盲重发。写后核对目标和引用。
- 用 `--wait` 等待，凭 `task_id` 查原任务。`gda watch --scene . --confirm` 只取一次快照。