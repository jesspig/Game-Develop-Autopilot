# 失败信封与结果恢复

## 读信封

成功看 `ok=true`、`data`、`meta`、`warnings`。失败看 `error.code`、`message`、`retryable`、`request_sent`。

区分参数错误、目标环境故障、确认缺失、业务失败和结果未知。`request_sent=true` 或发送状态不明时先读回，避免重复提交。

## 大输出

优先查单个属性或方法。按 `gda tree --args --help` 设置 `max_depth`、`max_nodes`，只保留所需节点和判定字段。

## 长任务与快照

用 `--wait` 指定等待秒数。若只收到运行中回执，保留 `task_id` 并检查目标和产物。等待超时或连接中断时不能推断失败或取消。

`gda watch --scene . --confirm` 返回一次节点快照，可核对路径、子节点数和处理状态。不要用它跟踪 job，也不要用编辑器快照证明游戏运行成功。