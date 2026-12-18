---
name: gda-runtime-verification
description: "用 GDA 运行并验证已构建工程的运行、调试、输入、画面与导出产物；问题在运行行为、日志、画面或导出结果时使用，不负责写场景与纯命令语法错误；启停、代码执行等高风险动作先过安全门禁。"
---

# 运行时验证

先 headless-first：只有视觉取证或必须观察窗口行为时才启动 GUI。所有运行验证都要留下可复核证据。

## 验证循环

1. 校验身份：`gda --version`、`gda commands --format json`；`gda driver status`，必要时 `gda driver use godot`。
2. 用 `gda list --help` 和 `gda list --class Node --what signals` 核对可观察成员。
3. 区分编辑中的场景和实际游戏实例。运行前核实项目提供的启动与观测方式，缺少运行证据就标未测。
4. 审阅后用 `gda watch --scene . --confirm` 获取编辑器节点快照。另查游戏日志和产物，确需视觉证据时才截图。
5. 读回：停止、输入释放、状态切换后都要再读一次，确认没有残留瞬时态。
6. 归档结论：只保留失败点、证据路径、修复前后差异。

## 安全边界

- 启动/停止游戏、代码执行、进程操作、运行期高风险信号属于高风险：审阅目标、参数与副作用后，再加 `--confirm`。
- 审阅后补 `--confirm`；非交互场景不自动补确认。
- 运行状态用只读动词读回，超时不重启第二份。
- 输出大时先限定节点、字段与树深度。

## 失败判读

- usage/environment：修参数或恢复目标，不重跑原调用。
- business/unknown：先读状态与日志，不重发；运行态执行已返回请求标识时，用 `gda get --runtime REQUEST_ID` 查询，及时保存终态结果。
- 视觉取证失败：说明是 GUI 未启动、取证权限还是目标不可见，不把空图当证据。

## 详细资料

- 无 GUI 的日志、监控、调试与进程观察读 [headless-runtime.md](references/headless-runtime.md)。
- 确需证明画面、布局、动画或 UI 状态时读 [visual-evidence.md](references/visual-evidence.md)。
- 启动失败、场景未就绪、运行错误、结果未知、取证失败时读 [runtime-failures.md](references/runtime-failures.md)。