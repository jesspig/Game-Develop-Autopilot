---
type: module
title: "从命令到编辑器"
description: "CLI 和插件共用组合语法，通过本地 IPC 传递计划。"
tags: [wiki, composition]
timestamp: 2026-12-17T23:40:00+08:00
resource: docs/wiki/modules/tools_registry.md
---

# 从命令到编辑器

## 解析与传输

`src/composition/grammar.hpp` 定义动词、可选目标、成员、参数形状和确认条件。CLI 将参数解析为 `InvocationPlan`，再把单步或多步封装为 `program.steps`。`src/cli/app/commands/composed_exec.cpp` 选择实例，通过已鉴权的本地连接发出 `program.run`。批量计划只提交一次，前序结果留在插件中供后续步骤引用。

## 校验与调度

`src/core/control/gcp_dispatcher.cpp` 接收请求。`src/composition/program.cpp` 在执行前检查整份计划，随后按顺序解析目标、代入引用并调用执行器。`src/composition/engine.cpp` 先按目标维度将 `managed` 交给托管桥、将 `runtime` 交给游戏桥。其他目标按动词分派，将属性和方法访问交给反射层，将场景增删与保存交给生命周期管理层，将文件、脚本及快照交给脚本层。访问场景、资源和编辑器对象的操作在 Godot 主线程执行。

CLI 的 `gda --help` 和 `gda commands --format json` 说明语法。要确认目标实际有哪些属性、方法和信号，请连接编辑器并使用 `list`。示例见[组合操作](../tool_surface_conventions.md)。