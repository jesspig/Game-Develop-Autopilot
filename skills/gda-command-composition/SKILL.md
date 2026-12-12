---
name: gda-command-composition
description: "使用 GDA 组合式命令面做发现、构造、解析输出与长任务跟踪；遇到命令语法、args-file、大输出、job/watch 或失败分类时使用。"
---

# 组合式 CLI 使用法

统一形式：`gda [--backend godot] <verb> --<dimension> value [flags]`。先按入口册的方法校验身份与 `surface=composed`；本册只处理如何把调用写对。

## 构造调用

1. 选动词：`get/set/list/call/signal/tree/resource/file/exec/txn/watch`；驱动操作用 `driver list/describe/status/use`。
2. 选定位维度：从 `gda commands --format json` 的契约读当前维度，例如 `--scene`、`--resource`、`--class`、`--singleton`、`--object-id`、`--docs`。
3. 复杂参数放临时 JSON 文件，传 `--args-file <path>`；结构输出用 `--format json`。
4. `--backend` 只能选择一个后端；当前为 `godot`。不要用环境变量或隐式端口改目标。
5. 写操作加 `--confirm` 前，先核对目标、字段、值、影响范围；缺确认返回 `confirmation_required` 且 `request_sent=false`。

## 发现

- `gda list --docs` 查诊断与文档入口。
- `gda list --class <class> --what methods` 查反射成员；`gda list --group <name> ...` 查分组能力。
- `gda call --singleton <name> --method <method>` 是通用逃生口，不是默认入口。
- 工具名、成员名、维度名以现场契约为依据，不背列表。

## 输出与长任务

- 大输出：优先字段过滤、`--tail`、`--cursor`、`--limit`；只取判断所需字段。
- 长任务：返回 job 标识后用 `gda watch <job-id>` 跟随；`--detach` 只用于确需后台执行的场景。
- 重连用 `gda watch --cursor <cursor>` 或对应状态入口，不重新发起同一工作。

## 失败分类

| 类别 | 判据 | 动作 |
| --- | --- | --- |
| usage | 参数/维度/后端不合法 | 修命令，不重发原样调用 |
| environment | 目标不可达、后端不可用 | 查 `gda driver status`，恢复环境 |
| confirmation | `confirmation_required` | 审阅后加 `--confirm`；非交互场景停止 |
| business | `ok=false`，`request_sent=true` | 读状态，按业务错误处理，不重复提交 |
| unknown | `request_sent` 缺失或不明确 | 查 job 与 read-back，不重发 |

详细模板见 [invocation-shapes.md](references/invocation-shapes.md)。
