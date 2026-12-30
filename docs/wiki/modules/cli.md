---
type: wiki
title: "命令行载体契约"
description: "按需查阅帮助，以动词和目标组合操作，逐步确认并回读批量计划的结果"
tags: [cli, contract]
timestamp: 2026-12-17T23:40:00+08:00
resource: docs/wiki/modules/cli.md
---

# 命令行载体契约

## 从帮助定位到操作

先运行 `gda --help` 查看入口，再用 `gda get --help` 选择读取方式，用 `gda get --scene --help` 查看场景目标的用法。继续输入 `gda get --scene . --property --help` 可查看属性参数。`remaining_required` 列出仍需填写的内容，`next_flags` 给出可继续添加的选项。帮助在本地生成，不会连接编辑器或执行操作。已知选项名时可以直接查询 `gda --scene --help`。

动词决定操作，目标选项定位对象，成员选项指定属性、方法或信号。例如 `gda get --scene . --property name` 读取当前场景根节点的名称。连接指定实例时使用 `--project`、`--id` 或 `--socket`。

## 写入前确认，写入后回读

以下示例假定当前场景根节点有 `visible` 属性。先读取原值，再确认写入，最后核对结果。需要保留原状态时，按相同步骤恢复原值。

```sh
gda get --scene . --property visible
gda set --scene . --property visible --value true --confirm
gda get --scene . --property visible
```

`get`、`list`、`tree` 通常可直接读取。指定 `--resource` 或 `--managed` 时，即使是 `get` 或 `list` 也要确认。其余动词每步都需要 `--confirm`，包括带 `--method` 的 `call` 和带 `--signal` 的 `signal`。两者的 `--args` 使用 JSON 数组。确认边界见[安全契约](../security_contract.md)。

## 托管成员与运行态请求

已加载托管桥且场景中存在挂载 C# 脚本的 `Player` 节点时，先列出成员，再按实际名称操作。下面假定该脚本提供 `Health` 属性。托管读取也要逐步确认。

```sh
gda list --managed Player --what properties --confirm
gda get --managed Player --property Health --confirm
gda set --managed Player --property Health --value 10 --confirm
gda get --managed Player --property Health --confirm
```

向已连接的游戏会话发送脚本时，`exec --runtime` 的目标是会话 ID。随后用响应中的 `request_id` 查询结果。以下 Bash 示例假定会话 ID 为 0，返回的请求 ID 为 1。

```sh
gda exec --runtime 0 --args '{"code":"return 1"}' --confirm
gda get --runtime 1
```

请求被接受仅说明提交成功。请用实际请求 ID 获取结果，参见[游戏桥](game_monitor.md)。

## 批量计划

`gda --batch` 从标准输入读取 JSONL。每行是一步的参数数组，省略可执行文件名。把连接目标、超时和输出格式等全局选项放在批量命令上，逐步写明确认。以下示例在 Bash 中通过一次调用提交写入和回读。

```sh
gda --batch <<'JSONL'
["set","--scene",".","--property","visible","--value","true","--confirm"]
["get","--scene",".","--property","visible"]
JSONL
```

用 `--as NAME` 给步骤结果命名。在同一计划的后续步骤中，`--memory NAME` 通过前序结果的 `object_id` 定位对象。要在值或调用参数中引用前序结果，可用单键 JSON 对象 `{"$ref":"NAME"}`。按步骤检查结果，回读失败时不能据此认定写入已撤销。

## 结果与等待

默认等待到请求超时。`--wait` 接受秒数，`--wait 0` 立即返回任务回执。若收到 `pending` 或 `running`，用 `gda task get ID` 查询同一实例的任务，避免重复写入。

单步直接读取 `data.value`，多步按顺序读取 `data.results` 中的 `ok` 和 `value`。执行中失败时，`error.message` 给出失败原因，`error.results` 包含已执行步骤及失败步。预检失败没有已执行步骤。

## 字段投影与输出流

需要只保留结果对象的部分键时，在命令外层加 `--fields`，值为逗号分隔的键名。投影作用于单步的 `data.value`、批量每个 `data.results[].value`，以及其他成功命令的 `data` 对象；信封顶层键保持不变。对象按原始键序保留命中的键，缺失键省略；数组逐项投影对象元素。字段过滤交给外部 `jq` 等脚本工具，CLI 不内置解释器。

```sh
gda get --scene . --property position --fields x,y
gda --fields name get --scene .
```

stdout 只输出 JSON 信封，诊断与建议写入 stderr。管道中默认输出紧凑单行，`--pretty` 仅用于终端阅读，不做终端检测。

## 程序化输入

`--args-file` 与 `--args` 二选一，从文件读取复杂 JSON 参数，避免 shell 引号转义。`--args-file -` 表示从标准输入读取，适用于单步命令；批量步骤内禁止使用 `-`，因为标准输入已用于 JSONL。批量每行仍可引用普通参数文件。

```sh
printf '%s' '{"max_depth":2}' | gda tree --scene . --args-file -
```

## 发现接口过滤

`gda commands --format json` 给出完整契约。需要最小语法面时，加 `--verb NAME` 与 `--dimension NAME`（可单用或组合）：

```sh
gda commands --verb get --dimension scene
```

过滤结果保留 `schema_version`、`surface`、`filter`、`commands`、`capabilities`、`global_flags` 与 `flags`。`capabilities` 只含命中的动词，`ref_dimensions` 收窄到指定维度，`confirm` 与 `confirm_refs` 反映该维度的确认要求。未知动词或维度返回用法错误，已知但无交集的组合返回空 `commands` 与空 `capabilities`。

## 只检模式

在命令或批量外层加 `--dry-run`，CLI 只解析并校验语法、定位目标格式、批量大小与确认门，返回 `data.dry_run`、`data.steps` 与 `data.plan`（每步动词、定位、成员、确认要求与别名），不连接编辑器、不发送请求、不产生写入。未确认的写步骤仍返回退出码 4 且 `request_sent` 为 `false`，只检不能绕过确认。它不校验编辑器内节点或资源是否真实存在，需要该结论时另行只读查询。

```sh
gda get --scene . --property name --dry-run
```

## 脚本配方

脚本先只检批量计划，再执行并按退出码分支，最后用 `jq` 取回结果。

```sh
gda --batch --dry-run < plan.jsonl
gda --batch --wait 5 < plan.jsonl > result.json
status=$?
case "$status" in
  0) jq '.data.results[] | {ok, value}' result.json ;;
  4) echo "confirmation required" >&2 ;;
  3) echo "usage error" >&2 ;;
  2) echo "transport failure" >&2 ;;
  *) echo "command failed" >&2 ;;
esac
```

## 进程契约

`--version` 输出与根 `VERSION` 一致。命令失败应检查退出码和返回的错误。stdout 只写 JSON 信封，诊断与建议写入 stderr；管道中输出紧凑单行，`--pretty` 仅用于终端阅读，不做终端检测。

| 退出码 | 含义 |
| --- | --- |
| 0 | 成功 |
| 1 | 操作失败 |
| 2 | 传输失败 |
| 3 | 用法错误 |
| 4 | 需确认 |
| 130 | 中断 |

退出码语义与错误码到退出码的映射冻结为公开契约，机器可读映射见 `gda commands --format json` 的 `contract.exit_codes` 与 `contract.gcp_exit_codes`。未确认的写操作在发送请求前返回退出码 4，`error.request_sent` 为 `false` 且无副作用。新增字段或新增错误码属于兼容变更；删除字段、改变退出码语义或改变信封顶层键属于破坏性变更，须按版本策略随主版本发布，不静默修改。批量执行中某步失败时保留已执行步骤的结果，详见[计划执行](../tool_base_design.md)。

测试入口见[测试体系](../tests.md)，构建入口见[构建与部署](../build.md)。