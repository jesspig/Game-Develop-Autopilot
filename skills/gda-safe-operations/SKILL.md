---
name: gda-safe-operations
description: "判断 GDA 高风险操作能否执行或重试。删除、覆盖、移动、执行代码、导出，或写到一半断线、不确定是否生效、需要回滚时使用。"
---

# 先判断能否执行

> **工具入口：** 本文 `gda` 指目标工程的 CLI 路径，不是 PATH 命令。从当前目录上溯含 `project.godot` 或 `ProjectSettings/ProjectVersion.txt` 的工程根；目标工程有有效 `.gda/install.json` 时，Windows 用其 `.gda/bin/gda.exe`，macOS/Linux 用其 `.gda/bin/gda`；安装损坏或缺失就提示修复，不自动安装、不改 PATH，也不回退或改用别的 CLI。多项目各用各自已装工程的入口。先按 `gda --help` 走三段式：选后端与实例、发现当前动作目录、再按目录校验执行。

1. 核实环回登记与实例，记录目标、参数、预期影响面。覆盖、重命名、移动或删除前检查归属、引用方和可恢复性。每次写前记录旧值及可用的恢复办法。
2. 用 `gda discover --action <name>` 或 `gda <action> --help` 查 `description`、`dimensions`、`input_schema` 与 `confirmation`；凡目录标为需确认的动作，审阅并获准后才逐步加 `--confirm`。非交互、目标不清或参数不全时不补确认，默认脱敏不放宽。
3. `CONFIRMATION_REQUIRED` 且 `request_sent=false` 表示未发出。参数或目录错误查帮助并重新发现（错误码 `21`/`22`/`23`/`24`），环境错误查实例。执行失败、超时或结果未知时先独立读回，不盲重发。
4. 核对内容、路径、状态与关联引用。报告确认范围、实际生效步骤和未决影响。原任务未查清或临时文件未清理时，不宣称已收尾。

## 按风险处理

- 要改多个对象或执行高影响操作，查[逐步确认示例](references/risk-and-confirmation.md)。
- 已断线、不知道是否写入，按[结果未知恢复](references/unknown-result-recovery.md)取证。
- 批量部分成功、需要恢复旧值或处理外部输入，查[回滚与敏感数据](references/rollback-and-sensitive-data.md)。
