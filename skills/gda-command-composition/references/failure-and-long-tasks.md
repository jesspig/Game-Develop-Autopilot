# 分清任务号、快照和完成结果

## 例：取回一次延迟返回的结果

1. 用 `gda --help` 与 `gda discover --format json` 确认目标实例与当前动作目录，按 `gda <action> --help` 查等待与取回规则。
2. 提交调用后保存统一信封中的任务标识，保持同一实例续查；仍在运行就保留标识继续查询。超时不代表取消。
3. 完成后检查 `ok`、`data.ok` 和 `warnings`。单步从 `data.value` 取结果，多步逐项检查 `data.results`。将返回内容与目标基线对照，不只看退出码。

`gda <action> --backend NAME --instance ID --<dimension> TARGET --confirm`

快照类动作只反映某一时刻状态，不能证明任务完成或运行进程状态；运行期请求的编号与 CLI 任务标识不是一回事，按目录说明分别处理，终态响应只能领取一次。

## 按失败证据行动

脚本按六态退出码分支：0 成功、1 操作失败、2 传输失败、3 用法错误、4 需确认、130 中断；错误码 `0`/`1`/`6..24`，其中目录类 `21` 未知 action、`22` 未知 dimension、`23` 目录外参数、`24` 目录或实例代次失配。执行前可加 `--dry-run` 只检语法、目标格式与确认门；未确认的写步骤仍返回 4，不能绕过确认。

先看 `error.code`、`error.message`、`error.request_sent` 和 `error.retryable`。结果不明优先按 unknown 处理。

| 分类 | 判据与动作 |
| --- | --- |
| usage | 参数或维度不在当前目录内，按 `gda <action> --help` 校对后重新发现目录。 |
| environment | 实例不可达或代次失配，核对环回登记、后端与实例，必要时显式清理失效登记。 |
| confirmation | `CONFIRMATION_REQUIRED` 且 `request_sent=false` 表示未发出。逐步审阅并获准再加 `--confirm`，非交互时停止。 |
| business | 已发送且返回明确执行错误，查 `error.results`（如有）定位失败步，读回受影响对象。 |
| unknown | 发送状态不明、断连或读回矛盾时查原任务与目标状态，不因可重试标志重复提交。 |

操作失败但返回不完整、或需要核对实际步骤与耗时，直接读工程 `.gda/logs/` 的分段文件：先看 `.gda/logs/operations/latest.json` 与 `.gda/logs/cli/latest.json` 定位插件会话段和 CLI 运行段，再用返回的 `request_id` 在 `.gda/logs/operations/sessions/<id>/events.jsonl` 与 `.gda/logs/cli/operations/runs/<id>/events.jsonl` 里筛选 `operation.step`、`operation.finished` 或 `operation.failed`，在 `data.result` 看步骤摘要。CLI 超时而插件仍完成属正常，两边分别判断；控制台原始文本在 `.gda/logs/editor-output/segments/<id>/output.log`，调试器与游戏错误在 `.gda/logs/debugger/runs/<id>/events.jsonl`。脚本可直接读取这些文件，无需预加载或打开面板；敏感字段默认脱敏，分享前自查。
