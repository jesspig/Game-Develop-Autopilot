---
name: gda-bootstrap
description: "首次使用 GDA、怀疑连错 Godot 工程或不知该用哪册时，核验 CLI 和目标，分派开发任务。"
---

# 从哪个工程开始

> **工具入口：** 下文 `gda` 是已解析的 CLI 可执行文件路径，不保证在 PATH 中。先按目标工程确定入口：有 `--project` 时以指定工程为准，否则从当前目录查找含 `project.godot` 的工程根。目标工程有有效 `.gda/install.json` 时，Windows 用该项目的 `.gda/bin/gda.exe`，macOS/Linux 用 `.gda/bin/gda`；项目级安装损坏或缺失时提示修复，禁止回退全局。无项目级安装才使用 PATH 上的全局 `gda`；两者都没有就报告未安装，不自动安装或修改 PATH。全局技能进入项目级工程时同样优先用项目 CLI；项目内 CLI 不操作其他工程。核验版本与命令能力后再执行。


1. 用 `gda --version` 和 `gda --help` 核验 CLI。查 `gda commands --format json`，要求 `data` 下有 `surface=composed`、`aliases=[]` 和 `capabilities`。不符就停止并报告。
2. 用 `gda driver list` 核对唯一后端，用 `gda driver describe godot` 查能力。`gda driver status` 只显示默认后端，可用 `--backend godot` 显式指定。
3. 选工程目录 `--project`、实例 `--id` 或已知端点 `--socket` 之一。多实例用 `--id`。已打开场景时，在目标工程执行 `gda --project . get --scene . --property name`，将返回的根节点名与目标场景对照。`meta` 可能只回显选择参数，不能单独证明连对了实例。目标不明时只做只读诊断。

## 按需求选册

| 用户要做什么 | 技能册 |
| --- | --- |
| 查属性签名、拼命令、引用上一步结果、解析报错 | `gda-command-composition` |
| 建工程、装配节点、挂脚本、保存场景或资源 | `gda-project-authoring` |
| 跑游戏、模拟输入、调试、截图或导出 | `gda-runtime-verification` |
| 删除、覆盖、执行代码或判断断线后能否重试 | `gda-safe-operations` |
| 限时做完可玩版本、验收交付 | `gda-game-jam-delivery` |
| 用 Blender 建模并导出到 Godot | `gda-blender-modeling` |

高风险任务先判安全门，再回目标册。未匹配时报告缺口。遵循 headless-first，仅视觉取证时打开可见窗口并保留证据。

## 现场核对

- 逐层后置帮助 `gda get --help` → `gda --scene --help` → `gda get --scene --help`。用 `gda list --scene . --property name` 查实例属性。
- 用 `--args-file` 传复杂参数，按 `gda tree --args --help` 限制输出。`gda --batch` 从标准输入读 JSONL。除 `get/list/tree` 外的组合动词和所有 `--resource`、`--managed` 访问都须逐步获准并加 `--confirm`。
- `CONFIRMATION_REQUIRED` 且 `request_sent=false` 表示未发送。用法错查帮助，环境错查实例，执行失败或结果不明先独立读回，禁止盲重发。写后核对目标和引用。
- 用 `--wait` 等待，凭 `task_id` 查原任务。`gda watch --scene . --confirm` 只取一次快照。