---
type: wiki
title: "工具分类与副作用"
description: "工具类别、副作用分布与动态工具注册约定。"
tags: [wiki, tool-surface]
timestamp: 2026-12-15T00:20:20+08:00
resource: docs/wiki/tool_surface_conventions.md
---

# 工具分类与副作用

计数依据见[工具面基线](tool_surface_baseline.md)。

## 类别分布口径

`by_category` 共 29 个类别键，合计 253；该分类口径与按域分布的口径不同，但总数一致。域分布含 37 个域键，合计 249 仅计域工具，域分布明细见 本地生成的域工具表。

## 副作用分布口径

目录口径下副作用分布共 10 类，合计 253：

| side_effect | 计数 |
| --- | --- |
| `None` | 147 |
| `WritesScene` | 29 |
| `ModifiesWindow` | 20 |
| `WritesFile` | 21 |
| `Destructive` | 7 |
| `GameRuntime` | 7 |
| `WritesConfig` | 8 |
| `ShowsAlert` | 4 |
| `Process` | 5 |
| `CodeExecute` | 5 |

仅域工具口径下，`None` 为 144 且 `CodeExecute` 为 4，其余类别与上表相同口径以基线分布为准。

## 动态工具

动态规格在启用时按存储条目数附加注册，禁用时跳过，且基线审计结果不变。动态数不写入基线总数。
