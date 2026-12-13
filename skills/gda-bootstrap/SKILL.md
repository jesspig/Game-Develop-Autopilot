---
name: gda-bootstrap
description: "GDA 组合式 CLI 总入口；第一次使用、需要校验 CLI 身份或后端、或不确定任务归属时使用；只路由到专用技能册，不执行具体场景。"
---

# GDA 启动与路由

用本册建立可信起点，再把任务路由到专用册。GDA 是 Godot 工程内的本地插件与本机 CLI，不是远程服务。

## 身份校验（先做）

1. `gda --version` 看版本与构建信息。
2. `gda commands --format json` 读命令契约：`surface=composed`、`aliases=[]`，动词仅 `get/set/list/call/signal/tree/resource/file/exec/txn/watch`，另有 `driver list/describe/status/use`。
3. `gda driver list` 与 `gda driver describe godot` 确认可用后端；当前只有 `godot`。
4. `gda driver status` 看目标选择状态；必须时用 `gda driver use godot` 显式固定。
5. 确认目标实例：缺省按当前目录解析工程；不在工程目录或存在多个存活实例时，用 `--id` 指定实例、`--project` 指定工程或 `--socket` 指定端点，三者只用其一，不靠默认猜测。

身份或命令面不符合就停下报告，不靠猜命令继续。WHY：旧命令、别名与隐式目标不属于当前组合面。

## 命令形式

`gda [--backend godot] <verb> --<dimension> value [flags]`

- 动词与定位维度从命令契约现场读取，不写死工具名、数量或旧写法。
- `--backend` 是唯一后端选择；一次调用只选一个后端。
- `--args-file` 传复杂 JSON 参数；`--format json` 取结构化结果；`--confirm` 只在审阅目标与参数后使用。
- 读回是交付条件：写、删、移动、运行、信号之后都要再用 `get/list/tree` 或相应只读入口核对。

## 路由

| 任务 | 技能册 |
| --- | --- |
| 命令语法、发现、输出、计时器、失败分类 | `gda-command-composition` |
| 建工程、场景、资源、脚本、装配、保存 | `gda-project-authoring` |
| 运行、调试、输入、视觉取证、导出 | `gda-runtime-verification` |
| 高风险操作、确认门、幂等与回滚 | `gda-safe-operations` |
| 限时交付、验收清单、收尾 | `gda-game-jam-delivery` |
| Blender 建模、改几何、导出模型到 Godot | `gda-blender-modeling` |

高风险任务在目标册之外叠加 `gda-safe-operations` 先判门禁；不属表中任何一类时，只在本册做只读诊断并报告，不臆测命令继续。

## 默认姿态

- headless-first：除视觉取证外不主动启动 GUI；视觉取证才打开可见窗口并留下截图/录制证据。
- 诊断先查 `gda list --docs` 与命令契约；不确定就只读、不重发。
- 失败先读信封 `error.code`、`retryable`、`request_sent`；返回 `confirmation_required` 时 `request_sent=false` 表示未提交，仍须按失败分类处理。
- `gda watch` 仅创建一次性计时器，不提供任务跟随或终态查询；结果未知时用只读动词读回，不重复提交。
- 退出码六态：0 成功、1 工具失败、2 传输、3 用法、4 需确认、130 中断；仅传输类失败可重试，`request_sent=true` 时先读回不重发。
