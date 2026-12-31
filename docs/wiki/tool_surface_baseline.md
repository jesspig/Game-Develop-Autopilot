---
type: wiki
title: "组合行为验收"
description: "从三段式发现、目录反射、读写验证和失败路径检查通用动作协议行为。"
tags: [wiki, composition]
timestamp: 2026-12-17T23:40:00+08:00
resource: docs/wiki/tool_surface_baseline.md
---

# 组合行为验收

## 先验证连接与目录

在图形编辑器中打开测试工程。`gda discover --instances` 核对 `.gda/instances` 中仅含环回 `127.0.0.1` 或 `::1` 的登记，用 `--backend` 与 `--instance` 固定目标；`gda discover --format json` 核对目录根的 `cli_version` 与 `capabilities.get` 自报的动作目录。将只读探测返回值与目标场景核对，避免对错误实例写入。

## 逐层验证

| 检查 | 方法 | 预期 |
| --- | --- | --- |
| 发现 | 依次运行 `gda --help`、`gda discover --help`、`gda discover --format json` | 从阶段入口收敛到当前实例的动作目录 |
| 动作帮助 | `gda discover --action <name>` 或 `gda <action> --help` | 返回 `description`、`dimensions`、`input_schema` 与 `confirmation` |
| 确认 | 对目录标为需确认的动作省略 `--confirm` | 退出码为 4，`request_sent=false`，回读原值不变 |
| 目录错误 | 提交目录外参数或不存在的维度 | 分别返回错误码 `23`、`22`，退出码 3 |
| 代次失配 | 使用旧目录配合新实例 | 返回错误码 `24`，要求重新发现 |
| 组合与回读 | 按[命令行示例](modules/cli.md)提交写入和回读 | 逐步结果与现场实际值一致 |
| 预检失败 | 把 `$ref` 引用放在绑定之前 | 拒绝计划，首步也未执行 |
| 执行失败 | 中间步骤目标不存在 | 结果包含失败步骤，后续步骤不再执行 |

验证时记录所用动作、维度、参数、确认条件和回读证据。测试层与复算方式见[测试体系](tests.md)。
