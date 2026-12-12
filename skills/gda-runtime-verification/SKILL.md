---
name: gda-runtime-verification
description: "在 Godot 编辑器或游戏进程中运行、调试、输入注入、视觉取证与导出验证；涉及 playtest、运行时错误、截图录像、导出产物时使用。"
---

# 运行时验证

先 headless-first：只有视觉取证或必须观察窗口行为时才启动 GUI。所有运行验证都要留下可复核证据。

## 验证循环

1. 校验身份：`gda --version`、`gda commands --format json`；`gda driver status`，必要时 `gda driver use --backend godot`。
2. 发现能力：`gda list --docs`，按需要反射 `--class`/`--singleton`/`--monitor`/`--debugger` 的成员。
3. 启动或驱动：用 `exec`/`call`/`signal`/`watch` 组合；参数复杂时用 `--args-file`。
4. 观察：读日志、监控值、调试状态；需要视觉证据时取证截图或录像到临时目录。
5. 读回：停止、输入释放、状态切换后都要再读一次，确认没有残留瞬时态。
6. 归档结论：只保留失败点、证据路径、修复前后差异。

## 安全边界

- 启动/停止游戏、代码执行、进程操作、运行期高风险信号属于高风险：先审阅，再加 `--confirm`。
- 返回 `confirmation_required` 且 `request_sent=false` 时未送达目标；非交互场景不自动补确认。
- 长运行用 `gda watch`，以 job 终态为准；超时重连，不重启第二份。
- 输出大时按字段裁剪、`--tail`/`--cursor` 分段。

## 失败判读

- usage/environment：修参数或恢复目标，不重跑原调用。
- business/unknown：先读状态、日志、job，不重发。
- 视觉取证失败：说明是 GUI 未启动、取证权限还是目标不可见，不把空图当证据。

细节见 [verification-playbook.md](references/verification-playbook.md)。
