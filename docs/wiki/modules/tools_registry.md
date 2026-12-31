---
type: module
title: "从命令到编辑器"
description: "CLI 按三段式发现通用动作目录，通过本地环回 IPC 传递 program.run 计划。"
tags: [wiki, composition]
timestamp: 2026-12-17T23:40:00+08:00
resource: docs/wiki/modules/tools_registry.md
---

# 从命令到编辑器

## 解析与传输

CLI 先按 `--backend` 与 `--instance` 选定环回实例，再经 `capabilities.get` 取得后端自报的 `action × dimension × input_schema` 目录；按目录校验动作、维度、参数与确认门后，将单步或多步封装为 `program.steps`，通过已鉴权的本地连接发出 `program.run`。组合计划只提交一次，前序结果留在插件中供 `$ref` 与 memory handle 引用。

## 校验与调度

插件独立核对目录代次、动作与维度合法性以及每步确认条件；代次失配返回错误码 `24`，目录外参数返回 `23`。随后按顺序解析目标、代入引用并调用执行器。访问场景、资源和编辑器对象的操作在后端宿主主线程执行（Godot 主线程或 Unity Editor 更新队列），执行每步前检查导出状态；导出期拒绝执行计划。

## 发现入口

`gda --help` 展示三段式阶段入口，`gda discover --format json` 输出当前实例目录根对象与 `cli_version`，`gda <action> --help` 展示该动作的描述、维度、`input_schema` 与确认规则。要确认目标实际成员，请按目录只读探测。示例见[组合操作](../tool_surface_conventions.md)与[命令行载体契约](cli.md)。
