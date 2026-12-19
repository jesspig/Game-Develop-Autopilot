# 运行时失败签名

先区分用法错误（usage，按后置帮助修正）、环境错误（environment，恢复实例或会话）和确认缺失（confirmation，重新审阅）。业务错误（business）查具体失败步骤，状态未知（unknown）保留原编号查证。

## 启动与场景未就绪

判据：启动调用失败、场景未打开、场景未 ready、目标实例不存在。动作：查 driver status、日志、场景状态与实例列表；不重复启动第二份。

## 运行错误

判据：日志出现脚本错误、引擎错误、监控值异常。动作：记录错误序列、发生阶段、相关路径；先只读复查，再决定是否修改。

## 结果未知

判据：读回缺失、超时重连后状态不明。动作：用只读动词读回确认；不重启相同工作。

## 视觉取证失败

判据：空图、不可见目标、窗口未启动、权限失败。动作：记录具体原因，不把失败取证写成成功证据。

## 导出后验证

导出期间不要补发编辑器调用。导出后验证文件存在、路径允许、内容非空并保留摘要。

## 项目日志回读

面板和游戏会话会清空显示，但项目级分段日志不会随面板清空。脚本可直接读工程 `.gda/logs/`，不必等编辑器面板加载。先读指针 `.gda/logs/operations/latest.json`、`.gda/logs/cli/latest.json`、`.gda/logs/editor-output/latest.json`、`.gda/logs/debugger/latest.json` 定位当前段，再按段读取：

- 插件侧操作：`.gda/logs/operations/sessions/<session-id>/events.jsonl`；CLI 侧操作：`.gda/logs/cli/operations/runs/<run-id>/events.jsonl`。
- 编辑器输出原始文本：`.gda/logs/editor-output/segments/<segment-id>/output.log`，每次启动游戏另起一段，旧段封存保留；面板清空只影响显示，不删旧段。
- 调试器/游戏运行：`.gda/logs/debugger/runs/<run-id>/events.jsonl`，每次运行一段，结束后保留；`.gda/logs/debugger/sessions/<editor-session>.json` 关联编辑器会话与运行。

每行事件是独立 JSON；用 `type` 区分 `operation.received`、`operation.step`、`operation.finished`、`operation.failed`、`console.message`、`console.error`、`debugger.error`、`game.ready` 等。用 `request_id` 关联 CLI 侧与插件侧：CLI 超时而插件仍可能完成，不能据一侧推断另一侧。`task_id`/`trace` 可辅助追踪。敏感字段默认脱敏，分享前自查；只筛需要的字段，不把完整日志输出到对话。
