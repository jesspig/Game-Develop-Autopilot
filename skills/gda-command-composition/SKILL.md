---
name: gda-command-composition
description: "GDA 组合式命令构造与失败信封判读；仅当问题在参数拼装、--args-file、大输出、watch 计时或失败分类时使用，不负责场景构建与运行取证。"
---

# 组合式 CLI 使用法

统一形式：`gda [--backend godot] <verb> --<dimension> value [flags]`。先自检身份：`gda --version` 与 `gda commands --format json`，确认 `surface=composed`；本册只处理如何把调用写对。

## 构造调用

1. 选动词：从命令契约读取当前动词，不用记忆列表。
2. 选定位维度：从 `gda commands --format json` 读当前维度，例如 `--scene`、`--resource`、`--class`、`--singleton`、`--process`、`--docs`。
3. 复杂参数放临时 JSON 文件，传 `--args-file <path>`；结构输出用 `--format json`。
4. 不要用环境变量或隐式端口改目标。
5. 写操作先核对目标、字段、值、影响范围，审阅后补 `--confirm`。

## 发现

- `gda list --docs` 查诊断与文档入口。
- `gda list --class <class> --what methods` 查反射成员；`gda list --group <name> ...` 查分组能力。
- 多实例时用 `--id` 消歧，或用 `--project`/`--socket` 显式指定。
- `gda call --singleton <name> --method <method>` 是对象方法逃生口；调用工具面已注册工具（含游戏运行态工具）用 `gda call --process <tool> --args '<扁平参数 JSON 对象>' --confirm`。两者都不是默认入口。
- 工具名、成员名、维度名以现场契约为依据，不背列表。

## 输出与计时

- 大输出：优先字段过滤、`--tail`、`--cursor`、`--limit`；只取判断所需字段。
- 需要延时安排后续动作时用 `watch`；不要把它的返回值当作任务标识。
- 需要确认工作是否完成时，用只读动词 `get` / `list` / `tree` 读回实际状态与产物；连接中断只重读状态，不重新发起同一工作。

## 失败分类

| 类别 | 判据 | 动作 |
| --- | --- | --- |
| usage | 参数/维度/后端不合法 | 修命令，不重发原样调用 |
| environment | 目标不可达、后端不可用 | 查 `gda driver status`，恢复环境 |
| confirmation | `confirmation_required` | 审阅后加 `--confirm`；非交互场景停止 |
| business | `ok=false`，`request_sent=true` | 读状态，按业务错误处理，不重复提交 |
| unknown | `request_sent` 缺失或不明确 | 查只读状态与 read-back，不重发 |

## 详细资料

- 参数复杂、需要判断 `--args-file` 或确认门提交形状时读 [construction-and-args.md](references/construction-and-args.md)。
- 需要反射、分组、诊断或 `call` 逃生口边界时读 [discovery-and-reflection.md](references/discovery-and-reflection.md)。
- 大输出、计时语义、失败信封分类不确定时读 [failure-and-long-tasks.md](references/failure-and-long-tasks.md)。
