---
name: gda-bootstrap
description: "GDA 组合式 CLI 的总入口；首次接触、需要判断该用哪册技能、验证 CLI 身份或启动 Godot 工程操作时使用；不替代具体场景册。"
---

# GDA 启动与路由

用本册建立可信起点，再把任务路由到专用册。GDA 是 Godot 工程内的本地插件与本机 CLI，不是远程服务。

## 身份校验（先做）

1. `gda --version` 看版本与构建信息。
2. `gda commands --format json` 读命令契约：`surface=composed`、`aliases=[]`，动词仅 `get/set/list/call/signal/tree/resource/file/exec/txn/watch`，另有 `driver list/describe/status/use`。
3. `gda driver list` 与 `gda driver describe --backend godot` 确认可用后端；当前只有 `godot`。
4. `gda driver status` 看目标选择状态；必须时用 `gda driver use --backend godot` 显式固定。

身份或命令面不符合就停下报告，不靠猜命令继续。

## 命令形式

`gda [--backend godot] <verb> --<dimension> value [flags]`

- 动词与定位维度从命令契约现场读取，不写死工具名、数量或旧写法。
- `--backend` 是唯一后端选择；一次调用只选一个后端。
- `--args-file` 传复杂 JSON 参数；`--format json` 取结构化结果；`--confirm` 只在审阅目标与参数后使用。
- 读回是交付条件：写、删、移动、运行、信号之后都要再用 `get/list/tree` 或相应只读入口核对。

## 路由

| 任务 | 技能册 |
| --- | --- |
| 命令语法、发现、输出、长任务、失败分类 | `gda-command-composition` |
| 建工程、场景、资源、脚本、装配、保存 | `gda-project-authoring` |
| 运行、调试、输入、视觉取证、导出 | `gda-runtime-verification` |
| 高风险操作、确认门、幂等与回滚 | `gda-safe-operations` |
| 限时交付、验收清单、收尾 | `gda-game-jam-delivery` |

## 默认姿态

- headless-first：除视觉取证外不主动启动 GUI；视觉取证才打开可见窗口并留下截图/录制证据。
- 诊断先查 `gda list --docs` 与命令契约；不确定就只读、不重发。
- 失败先读信封 `error.code`、`retryable`、`request_sent`；返回 `confirmation_required` 时 `request_sent=false` 表示未提交，仍须按失败分类处理。
- 长任务用 `gda watch` 跟随到终态，不以重复提交代替等待。

详情见 [command-composition.md](references/command-composition.md)。
