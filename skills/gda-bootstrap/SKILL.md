---
name: gda-bootstrap
description: "核验 GDA CLI 与目标实例，分派开发任务；首次配置、怀疑连错实例、不知该用哪册、确认后端与实例时使用。"
---

# 从哪个实例开始

> **工具入口：** 本文 `gda` 指目标工程的 CLI 路径，不是 PATH 命令。从当前目录上溯含 `project.godot` 或 `ProjectSettings/ProjectVersion.txt` 的工程根；目标工程有有效 `.gda/install.json` 时，Windows 用其 `.gda/bin/gda.exe`，macOS/Linux 用其 `.gda/bin/gda`；安装损坏或缺失就提示修复，不自动安装、不改 PATH，也不回退或改用别的 CLI。多项目各用各自已装工程的入口。先按 `gda --help` 走三段式：选后端与实例、发现当前动作目录、再按目录校验执行。

## 三段式入口

1. 选后端与实例：`gda --help` 看阶段入口，`gda discover --instances` 查看 `.gda/instances` 中的环回登记（仅允许 `127.0.0.1` 与 `::1`），`gda discover --prune-stale` 仅在需要时显式清理失效登记。用 `--backend` 与 `--instance` 唯一选定目标，目标不清时只做只读诊断。实例登记的 `backend` 标明 `godot` 或 `unity`，由后端自报，不凭工程文件猜测。
2. 发现动作目录：`gda discover --format json` 或 `gda commands --format json` 取当前实例目录根对象，核对 `cli_version` 与 `capabilities.get` 自报的 `action × dimension × input_schema`；不复用上一轮目录，不硬编码动作名。
3. 按目录执行：`gda discover --action <name>` 或 `gda <action> --help` 查描述、维度、`input_schema` 与 `confirmation`。通用调用形态为 `gda <action> --backend NAME --instance ID --<dimension> TARGET --args JSON --confirm`；程序组合用 `$ref` 与 memory handle 引用，经 `program.run` 执行。

## 按需求选册

| 用户要做什么 | 技能册 |
| --- | --- |
| 查动作签名、拼参数、引用上一步结果、解析报错 | `gda-command-composition` |
| 从零做游戏、新建 Godot 工程、搭场景/UI/角色/关卡、装配节点、挂脚本、保存场景或资源 | `gda-project-authoring` |
| 把 AI 用纯脚本生成的工程重组为人类可读的节点结构 | `gda-project-restructure` |
| 跑游戏、模拟输入、调试、截图或导出 | `gda-runtime-verification` |
| 删除、覆盖、执行代码或判断断线后能否重试 | `gda-safe-operations` |

上表按 Godot 工程组织；Unity 工程按本轮目录动作操作，不套用 Godot 节点术语。高风险任务先判安全门，再回目标册。未匹配时报告缺口。遵循 headless-first，仅视觉取证时打开可见窗口并保留证据。

## 安装与卸载边界

- 只做项目级安装：一键脚本按工程标记自动识别 Godot 或 Unity（双标记时用 `--backend` 明确指定），把 CLI 装到 `.gda/bin/`、后端桥接装到 `addons/game-develop-autopilot/`（Godot）或 `Assets/GdaUnityBridge/`（Unity）、项目 GDA 技能到对应项目技能目录，并写入 `.gda/install.json`。不提供全局安装选项，不改 PATH，不写用户目录，不替用户新建或切换工程。
- 安装后确认项目根 `.gitignore` 的 GDA 托管块存在，至少忽略 `/.gda/`、`/addons/game-develop-autopilot/`、安装临时/备份路径和 6 个 GDA 项目技能目录；缺失就补齐该块，保留用户原有条目，不改无关路径。GDA 自己不提交这些文件，是否提交 `.gitignore` 改动由用户决定。
- 卸载按工程逐个处理：停编辑器，先保存需要的日志——删 `.gda/` 会连同日志一起删除；再删插件、`.gda/`、项目 GDA 技能目录，并移除 `.gitignore` 的 GDA 托管块。

## 现场核对

- 逐层渐进帮助：`gda --help` → `gda discover --help` → `gda discover --format json` → `gda <action> --help`。按 `input_schema` 绑定维度，按 `confirmation` 决定是否必须审阅确认，不凭记忆拼旧选项。
- 复杂参数放入 `--args` 或允许的临时参数文件；默认脱敏，输出大时裁剪字段，分享前自查。
- `CONFIRMATION_REQUIRED` 且 `request_sent=false` 表示未发送；退出码六态 `0/1/2/3/4/130`，目录类错误码 `21` 未知 action、`22` 未知 dimension、`23` 目录外参数、`24` 目录或实例代次失配。用法错查帮助，环境错查实例，执行失败或结果不明先独立读回，禁止盲重发。写后核对目标和引用。
