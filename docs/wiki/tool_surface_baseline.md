---
type: wiki
title: "工具面基线数据"
description: "从注册定义生成工具目录并验证工具分布。"
tags: [wiki, tool-surface]
timestamp: 2026-12-15T00:20:20+08:00
resource: docs/wiki/tool_surface_baseline.md
---

# 工具面基线数据

工具目录由当前注册定义生成。计数口径见[工具面约定](tool_surface_conventions.md)。

## 基线数据文件

基线数据文件为 `tool_catalog_baseline.json`，字段含 `catalog_total`、`domain_total`、`meta_total`、`system_total`、`domain_count`、`by_domain`、`by_category`、`by_side_effect`、`alias_count`、`schema_non_empty`、`schema_empty`、`tools` 等；`schema` 字段恒为 1。

## 总数构成

目录总数 253 等于域工具 249 加元工具 3 加系统工具 1；37 个域的工具数之和等于 249，域计数只含域工具。元工具与系统工具的构成见 [工具注册与分发](modules/tools_registry.md)。

## 审计命令

运行 `bun run gda-dev-tools audit-tools --json` 查看工具目录，使用 `--report` 查看按域和副作用汇总的报告。

## 域工具大户

Physics 46、Render 29、Editor 16、Nav 14 为最大的四个域，单域工具数最大值为 46。该结论为分布观测，不是配额。

## 基线工具记录

每条记录包含工具名、类别、域、副作用、标志和参数信息。测试构建和 CI 会执行 `bun devtools/render-tools-pages.ts` 重建目录与两份域工具表。独立运行文档守卫前先执行该命令。
