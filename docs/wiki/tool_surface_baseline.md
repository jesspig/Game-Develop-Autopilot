---
type: wiki
title: "工具面基线数据"
description: "基线数据文件、目标面、能力矩阵、审计命令与域工具分布的权威数值。"
tags: [wiki, tool-surface]
timestamp: 2026-12-15T00:20:20+08:00
resource: docs/wiki/tool_surface_baseline.md
---

# 工具面基线数据

本页是工具面基线数据的权威页：目录总数构成、目标面数值、能力矩阵口径、审计命令输出与域工具分布以本页为准，其余页面引用本页数值。逐域工具清单见 [A 组页](modules/tools_ops_a.md) 与 [B 组页](modules/tools_ops_b.md)；计数方法约定见 [工具面约定](tool_surface_conventions.md)。

## 基线数据文件

基线数据文件为 `tool_catalog_baseline.json`，字段含 `catalog_total`、`domain_total`、`meta_total`、`system_total`、`domain_count`、`by_domain`、`by_category`、`by_side_effect`、`alias_count`、`schema_non_empty`、`schema_empty`、`tools` 等；`schema` 字段恒为 1。

## 总数构成

目录总数 253 等于域工具 249 加元工具 3 加系统工具 1；37 个域的工具数之和等于 249，域计数只含域工具。元工具与系统工具的构成见 [工具注册与分发](modules/tools_registry.md)。

## 目标面数据

目标面数据文件为 `tool_surface_target.json`：当前值 `catalog_current` 为 253，目标值 `catalog_target` 与期望值 `catalog_expected` 均为 280，目标区间为 252 到 308。目标值不是当前目录的描述。

## 能力矩阵

能力矩阵文件为 `capability_matrix.json`：行数 564，唯一工具 564，另有目录行 568 与严格冗余 32（`strict_redundant_count`）；`mapped` 与 `kept` 之和为 568，其中 `kept` 253 等于目录总数。矩阵行与目录行口径不同，不可混加。严格冗余与已映射行数的计数方法见 [工具面约定](tool_surface_conventions.md)。

## 审计命令

审计命令 `audit-tools` 的默认 JSON 输出与基线数据逐字段一致，含 `by_domain`、`by_category`、`by_side_effect` 三种分布；`--baseline` 与 `--target` 各自只输出对应数据文件内容。

## 域工具大户

Physics 46、Render 29、Editor 16、Nav 14 为最大的四个域，单域工具数最大值为 46。该结论为分布观测，不是配额。

## 基线工具记录

每条基线工具记录含 `name`、`category`、`domain`、`side_effect`、`flags`、`param_count`、`has_action_schema` 字段；`has_action_schema` 为真当且仅当该工具在能力矩阵中有动作映射。元工具的 `param_count` 可为 null。

## 热点工具名

热点清单 `hot_names` 共 5 个：`property_get`、`property_set`、`create_scene_node`、`get_scene_tree`、`capture_editor_viewport`。热点清单不改变目录总数。

## 基线变更

任何工具的增删改须同步更新基线三文件（`tool_catalog_baseline.json`、`tool_surface_target.json`、`capability_matrix.json`），并通过审计与契约测试两道校验；数值不一致即视为漂移。
