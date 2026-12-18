---
name: gda-bootstrap
description: "GDA 组合式 CLI 总入口；第一次使用、需要校验 CLI 身份或后端、或不确定任务归属时使用；只路由到专用技能册，不执行具体场景。"
---

# GDA 启动与路由

用本册建立可信起点，再把任务路由到专用册。GDA 是 Godot 工程内的本地插件与本机 CLI，不是远程服务。

## 身份校验（先做）

1. `gda --version` 看版本与构建信息。
2. 用 `gda --help` 看入口，用 `gda commands --format json` 核对 `surface=composed`、`aliases=[]` 与 `data.capabilities`。身份或契约不符就停止并报告。
3. 用 `gda driver list`、`gda driver describe godot` 和 `gda driver status` 核对唯一后端。需要显式指定时用 `--backend godot`。
4. 用 `--project` 指定工程，多实例时改用 `--id` 消歧。只有已知端点时才用 `--socket`。

## 从帮助到读回

- 从 `gda get --help` 查可用定位方式，用 `gda --scene --help` 查参数适用范围，再用 `gda get --scene --help` 看具体组合。
- 用 `gda list --class Node --what properties` 发现成员，再用 `gda get --scene . --property name` 读编辑中场景的根节点名。
- 用 `--args-file` 传复杂参数。多步计划先查 `gda --batch --help`，用 `gda --batch` 从标准输入读 JSONL，每行一组参数。
- 除 `get`、`list`、`tree` 外都要逐步审阅后加 `--confirm`，所有 `--resource` 和 `--managed` 访问也要确认。写完独立读回目标与关联引用。

## 路由

| 任务 | 技能册 |
| --- | --- |
| 命令语法、发现、输出、批量计划、失败分类 | `gda-command-composition` |
| 建工程、场景、资源、脚本、装配、保存 | `gda-project-authoring` |
| 运行、调试、输入、视觉取证、导出 | `gda-runtime-verification` |
| 高风险操作、确认门、幂等与回滚 | `gda-safe-operations` |
| 限时交付、验收清单、收尾 | `gda-game-jam-delivery` |
| Blender 外部建模、导出模型到 Godot | `gda-blender-modeling` |

高风险任务在目标册之外叠加 `gda-safe-operations` 先判门禁；不属表中任何一类时，只在本册做只读诊断并报告，不臆测命令继续。

## 默认姿态

- headless-first：除视觉取证外不主动启动 GUI；视觉取证才打开可见窗口并留下截图/录制证据。
- 用 `gda tree --args --help` 查遍历上限，缩小大输出后只记录证据字段。
- 失败先看 `error.code` 与 `error.request_sent`。`CONFIRMATION_REQUIRED` 且 `request_sent=false` 表示尚未发送。用法错误修参数，环境错误查实例，执行失败或结果不明先读回，禁止盲目重发。
- 用 `--wait` 等待任务完成。收到运行中回执时保留任务标识。`gda watch --scene . --confirm` 仅取一次节点快照，不能证明任务完成。