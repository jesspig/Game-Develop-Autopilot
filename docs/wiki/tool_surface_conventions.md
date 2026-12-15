---
type: wiki
title: "别名与动作约定"
description: "别名、单工具动作、严格冗余、类别与副作用分布的计数方法，以及动态工具的注册约定。"
tags: [wiki, tool-surface]
timestamp: 2026-12-15T00:20:20+08:00
resource: docs/wiki/tool_surface_conventions.md
---

# 别名与动作约定

本页约定工具面若干计数口径：别名条目的构成与计数、单工具动作数的统计方法、严格冗余的计数、类别与副作用的分布口径，以及动态工具的注册方式。计数所依据的基线数据文件见 [工具面基线](tool_surface_baseline.md)。

## 别名计数方法

别名为基线中的 `alias_mappings` 数组长度，本轮实测 317 条；每条含 `name`、`canonical`、`action` 三字段。别名不计入目录总数。逐条别名映射的呈现形式见 [A 组页](modules/tools_ops_a.md) 的别名节。

## 动作计数方法

单工具动作数为能力矩阵中映射到该工具的不同 `action` 值个数。本轮矩阵分组实测最大值为 9（`resource_query`）；未映射工具的动作数为 0。该最大值是本轮观测结论，不是运行时上限或配额，无测试断言把它钉为上限，本文档不将其写为单工具动作上限。

## 严格冗余计数

基线 `strict_redundant_count` 为 32；能力矩阵的已映射 315 行加目录 253 行等于目录映射总行数 568。冗余数不另行删除目录项。目录总数的权威数据见 [工具面基线](tool_surface_baseline.md)。

## 类别分布口径

`by_category` 共 29 个类别键，合计 253；该分类口径与按域分布的口径不同，但总数一致。域分布含 37 个域键，合计 249 仅计域工具，域分布明细见 [A 组页](modules/tools_ops_a.md) 与 [B 组页](modules/tools_ops_b.md)。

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
