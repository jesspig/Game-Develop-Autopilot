---
name: gda-runtime-verification
description: "用 GDA 运行并验证已构建工程的运行、调试、输入、画面与导出产物；问题在运行行为、日志、画面或导出结果时使用，不负责写场景与纯命令语法错误；启停、代码执行等高风险动作先过安全门禁。"
---

# 运行时验证

先 headless-first：只有视觉取证或必须观察窗口行为时才启动 GUI。所有运行验证都要留下可复核证据。

## 验证循环

1. 校验身份：`gda --version`、`gda commands --format json`；`gda driver status`，必要时 `gda driver use godot`。
2. 发现能力：`gda list --docs`，按需要反射 `--class`/`--singleton`/`--monitor`/`--debugger` 的成员。
3. 启动或驱动：用 `exec`/`call`/`signal`/`watch` 组合；运行态工具面经 `call --process <tool> --args '<扁平参数 JSON 对象>' --confirm`；参数复杂时用 `--args-file`。
4. 观察：读日志、监控值、调试状态；需要视觉证据时取证截图或录像到临时目录。
5. 读回：停止、输入释放、状态切换后都要再读一次，确认没有残留瞬时态。
6. 归档结论：只保留失败点、证据路径、修复前后差异。

## 安全边界

- 启动/停止游戏、代码执行、进程操作、运行期高风险信号属于高风险：审阅目标、参数与副作用后，再加 `--confirm`。
- 审阅后补 `--confirm`；非交互场景不自动补确认。
- 运行状态用只读动词读回，超时不重启第二份。
- 输出大时按字段裁剪、`--tail`/`--cursor` 分段。

## 失败判读

- usage/environment：修参数或恢复目标，不重跑原调用。
- business/unknown：先读状态与日志，不重发；命令面没有 job 查询命令，未知结果只能只读读回确认。
- 视觉取证失败：说明是 GUI 未启动、取证权限还是目标不可见，不把空图当证据。

## 详细资料

- 无 GUI 的日志、监控、调试与进程观察读 [headless-runtime.md](references/headless-runtime.md)。
- 确需证明画面、布局、动画或 UI 状态时读 [visual-evidence.md](references/visual-evidence.md)。
- 启动失败、场景未就绪、运行错误、结果未知、取证失败时读 [runtime-failures.md](references/runtime-failures.md)。
