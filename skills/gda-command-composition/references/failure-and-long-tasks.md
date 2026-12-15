# 失败信封与结果恢复

## 读信封

成功看 `ok=true`、`data`、`meta`、`warnings`。失败看 `error.code`、`message`、`retryable`、`request_sent`。

五类分类见 SKILL.md 失败分类表；仅传输类可重试，`request_sent=true` 时先读回确认副作用、不重发，结果未知只读回不重发。

## 大输出

先用字段过滤、`--limit` 或 `--tail` 缩小。需要续读时用 `--cursor`。只把结论字段带进上下文，不贴完整日志。

## 计时与结果确认

1. `watch` 动词映射为 `create_timer`，只创建一个 SceneTreeTimer；它不返回 job id，也没有任务终态可跟随。
2. 用 `gda commands --format json` 确认 `watch` 仍在命令面，再按现场维度与参数构造调用；维度与参数含义以命令契约和反射发现为准。
3. 需要确认某段延时后的状态时，用只读动词读回实际结果与产物；计时器到期不等于任务成功。
4. 连接中断或超时只重读状态；不启动第二份相同工作。

## 取消与不确定结果

请求取消后读回实际阶段，不把“已请求取消”写成“已取消”。连接中断、超时、`request_sent` 缺失都按 unknown 处理，先查只读状态与 read-back。
