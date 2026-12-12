# 失败信封与长任务恢复

## 读信封

成功看 `ok=true`、`data`、`meta`、`warnings`。失败看 `error.code`、`message`、`retryable`、`request_sent`。

五类处理：

| 类别 | 判据 | 动作 |
| --- | --- | --- |
| usage | 参数/维度/后端/action 不合法 | 修命令，不重发原样调用 |
| environment | 目标不可达、后端不可用 | 查 `gda driver status`，恢复环境 |
| confirmation | `confirmation_required` 且 `request_sent=false` | 审阅后补 `--confirm`；非交互停止 |
| business | `ok=false` 且 `request_sent=true` | 按业务错误处理，不重复提交 |
| unknown | `request_sent` 缺失或不明确 | 查 job 与 read-back，不重发 |

## 大输出

先用字段过滤、`--limit` 或 `--tail` 缩小。需要续读时用 `--cursor`。只把结论字段带进上下文，不贴完整日志。

## 长任务

1. 记录 job id、目标实例、起始 cursor。
2. `gda watch <job-id> --cursor <cursor> --format json` 跟随到终态。
3. 超时只重连；不启动第二份相同工作。
4. 终态后做 read-back，确认状态与产物。

## 取消与不确定结果

取消 job 后读回实际阶段，不把“已请求取消”写成“已取消”。连接中断、超时、`request_sent` 缺失都按 unknown 处理，先查 job 与只读状态。
