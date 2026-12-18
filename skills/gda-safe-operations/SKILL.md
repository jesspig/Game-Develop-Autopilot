---
name: gda-safe-operations
description: "判断 GDA 高风险操作能否执行或重试。删除、覆盖、移动、执行代码、进程控制、导出前，或写到一半断线、需要回滚时使用。"
---

# 先判断能否执行

1. 核实工程和实例，记录目标、参数、预期影响面。覆盖、重命名、移动或删除前检查归属、引用方和可恢复性。每次写前记录旧值及可用的恢复办法。
2. 查 `gda --confirm --help` 和具体组合的后置帮助。除 `get/list/tree` 外的组合动词和所有 `--resource`、`--managed` 访问都须确认。审阅并获准后才逐步加 `--confirm`。非交互、目标不清或参数不全时不补确认。
3. `CONFIRMATION_REQUIRED` 且 `request_sent=false` 表示未发出。参数错误查帮助，环境错误查实例。执行失败、超时或结果未知时先独立读回，不盲重发。
4. 核对内容、路径、状态与关联引用。报告确认范围、实际生效步骤和未决影响。原任务未查清或临时文件未清理时，不宣称已收尾。

## 按风险处理

- 要改多个对象或执行高影响操作，查[逐步确认示例](references/risk-and-confirmation.md)。
- 已断线、不知道是否写入，按[结果未知恢复](references/unknown-result-recovery.md)取证。
- 批量部分成功、需要恢复旧值或处理外部输入，查[回滚与敏感数据](references/rollback-and-sensitive-data.md)。
