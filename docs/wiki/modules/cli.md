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

## 进程契约

`--version` 输出与根 `VERSION` 一致。命令失败应检查退出码和返回的错误。

| 退出码 | 含义 |
| --- | --- |
| 0 | 成功 |
| 1 | 操作失败 |
| 2 | 传输失败 |
| 3 | 用法错误 |
| 4 | 需确认 |
| 130 | 中断 |

测试入口见[测试体系](../tests.md)，构建入口见[构建与部署](../build.md)。