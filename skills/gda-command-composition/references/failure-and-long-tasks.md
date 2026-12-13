# 失败信封与结果恢复

## 读信封

成功看 `ok=true`、`data`、`meta`、`warnings`。失败看 `error.code`、`message`、`retryable`、`request_sent`。

五类处理：

| 类别 | 判据 | 动作 |
| --- | --- | --- |
| usage | 参数/维度/后端/action 不合法 | 修命令，不重发原样调用 |
| environment | 目标不可达、后端不可用 | 查 `gda driver status`，恢复环境 |
| confirmation | `confirmation_required` 且 `request_sent=false` | 审阅后补 `--confirm`；非交互停止 |
| business | `ok=false` 且 `request_sent=true` | 按业务错误处理，不重复提交 |
| unknown | `request_sent` 缺失或不明确 | 查只读状态与 read-back，不重发 |

失败类别与退出码对应：传输类对应 environment（退出码 2），需确认对应 confirmation（退出码 4），用法对应 usage（退出码 3），业务失败对应 business（退出码 1），中断对应 unknown（退出码 130）。只有传输类失败标记为可重试；退出码 1 且 `request_sent=true` 时不重发，先读回确认副作用。命令面没有 job 查询命令，结果未知只能用只读动词读回状态。

## 大输出

先用字段过滤、`--limit` 或 `--tail` 缩小。需要续读时用 `--cursor`。只把结论字段带进上下文，不贴完整日志。

## 计时与结果确认

1. `watch` 动词映射为 `create_timer`，只创建一个 SceneTreeTimer；它不返回 job id，也没有任务终态可跟随。
2. 用 `gda commands --format json` 确认 `watch` 仍在命令面，再按现场维度与参数构造调用；维度与参数含义以命令契约和反射发现为准。
3. 需要确认某段延时后的状态时，用只读动词读回实际结果与产物；计时器到期不等于任务成功。
4. 连接中断或超时只重读状态；不启动第二份相同工作。

## 取消与不确定结果

请求取消后读回实际阶段，不把“已请求取消”写成“已取消”。连接中断、超时、`request_sent` 缺失都按 unknown 处理，先查只读状态与 read-back。
