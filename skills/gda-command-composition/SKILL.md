---
name: gda-command-composition
description: "GDA 组合式命令构造与失败信封判读；仅当问题在参数拼装、渐进帮助、--args-file、批量计划、结果引用、大输出、watch 快照或失败分类时使用，不负责场景构建与运行取证。"
---

# 组合式 CLI 使用法

先用 `gda --version` 核验 GDA，确认 `gda commands --format json` 返回 `surface=composed`。用 `gda driver status` 核对后端与目标。

## 按需发现

1. `gda --help` 查入口，`gda list --help` 查定位维度和成员，`gda --what --help` 查选项，`gda list --what --help` 核对组合。
2. 用 `gda list --class Node --what methods` 发现方法，按需用 `gda list --scene . --method get_child_count` 查实例签名。
3. 对照 `data.capabilities` 选一个定位维度和至多一个成员。复杂参数用 `--args-file`。
4. `get`、`list`、`tree` 可先读基线，涉及 `--resource` 或 `--managed` 时仍须确认。其余动词审阅影响后逐步加 `--confirm`。

## 执行与核对

- 单步用 `gda --backend godot get --scene . --property name`。多实例用 `--id` 消歧。
- 多步用 `gda --batch --wait 5` 从标准输入读 JSONL。每行是一组参数，`--as` 绑定结果，`--memory` 定位前序对象。失败即停，已执行步骤不会自动回滚。
- 大输出先限定目标和字段。需要节点快照时审阅后用 `gda watch --scene . --confirm`。任务受理后仍须独立读回状态和产物。

## 失败分类

| 类别 | 判据 | 动作 |
| --- | --- | --- |
| usage | 参数/维度/后端不合法 | 修命令，不重发原样调用 |
| environment | 目标不可达、后端不可用 | 查 `gda driver status`，恢复环境 |
| confirmation | `CONFIRMATION_REQUIRED` 且 `request_sent=false` | 审阅后加 `--confirm`；非交互场景停止 |
| business | `ok=false`，`request_sent=true` | 读状态，按业务错误处理，不重复提交 |
| unknown | `request_sent` 缺失或不明确 | 查只读状态与 read-back，不重发 |

## 详细资料

- 批量引用、参数复杂、需要判断 `--args-file` 或确认门提交形状时读 [construction-and-args.md](references/construction-and-args.md)。
- 需要反射、分组、诊断或 `call` 逃生口边界时读 [discovery-and-reflection.md](references/discovery-and-reflection.md)。
- 大输出、快照语义、失败信封分类不确定时读 [failure-and-long-tasks.md](references/failure-and-long-tasks.md)。