# 分清任务号、快照和完成结果

## 例：取回一次延迟返回的查询

1. `--wait` 以秒计。用 `gda get --scene . --property name --wait 0` 请求立即返回任务号。若已得到最终值，直接核对。
2. 收到 `data.task_id` 时，保持同一实例，将 `gda task get ID --wait 5` 的 `ID` 替换为原任务号。若仍在运行，保留标识继续查原任务。超时不代表取消。
3. 完成后查 `ok`、`data.ok` 和 `warnings`。单步从 `data.value` 取根名，多步逐项检查 `data.results`。将返回内容与目标场景基线对照。

`gda watch --scene . --confirm` 经审阅后只取一次编辑器快照，可查 `path`、`child_count` 和 `processing`，不能证明任务完成或游戏进程状态。`gda get --runtime REQUEST_ID` 使用游戏请求的正整数 ID，完成响应只能领取一次，勿填 CLI 任务号。

## 按失败证据行动

脚本按退出码分支：0 成功、1 操作失败、2 传输失败、3 用法错误、4 需确认、130 中断；机器可读映射见 `gda commands --format json` 的 `contract.exit_codes`。执行前可加 `--dry-run` 只检语法、目标格式与确认门；未确认写步骤仍返回 4，不能绕过确认。

先看 `error.code`、`error.message`、`error.request_sent` 和 `error.retryable`。结果不明优先按 unknown 处理。

| 分类 | 判据与动作 |
| --- | --- |
| usage | 参数或维度不合法，给原命令末尾加 `--help` 校对必填项。 |
| environment | 实例不可达，检查工程、实例和插件。后端名异常再查 `gda driver status`。 |
| confirmation | `CONFIRMATION_REQUIRED` 且 `request_sent=false` 表示未发出。逐步审阅并获准再加 `--confirm`，非交互时停止。 |
| business | 已发送且返回明确执行错误，查 `error.results`（如有）定位失败步，读回受影响对象。 |
| unknown | 发送状态不明、断连或读回矛盾时查原任务与目标状态，不因可重试标志重复提交。 |

操作失败但返回不完整、或需要核对实际步骤与耗时，直接读工程 `.gda/logs/` 的分段文件：先看 `.gda/logs/operations/latest.json` 与 `.gda/logs/cli/latest.json` 定位插件会话段和 CLI 运行段，再用返回的 `request_id` 在 `.gda/logs/operations/sessions/<id>/events.jsonl` 与 `.gda/logs/cli/operations/runs/<id>/events.jsonl` 里筛选 `operation.step`、`operation.finished` 或 `operation.failed`，在 `data.result` 看步骤摘要。CLI 超时而插件仍完成属正常，两边分别判断；控制台原始文本在 `.gda/logs/editor-output/segments/<id>/output.log`，调试器与游戏错误在 `.gda/logs/debugger/runs/<id>/events.jsonl`。脚本可直接读取这些文件，无需预加载或打开面板；敏感字段默认脱敏，分享前自查。
