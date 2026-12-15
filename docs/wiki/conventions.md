---
type: wiki
title: "工程约定"
description: "日志类别、命令行与协议信封、版本来源、源文件登记与工具命名的工程契约约定。"
tags: [wiki, conventions]
timestamp: 2026-12-15T00:20:20+08:00
resource: docs/wiki/conventions.md
---

# 工程约定

本页只记录工程级契约的形态与边界。工具与测试的计数结论不在本页复写，分别见[测试总表](tests.md)与[工具面基线](tool_surface_baseline.md)。

## 日志类别

- 日志类别共 5 类：`System`、`Transport`、`Tools`、`Resources`、`Prompts`。每条日志必属其一。
- 界面过滤额外提供的 `All` 项不算类别。
- 本页不规定日志正文格式。

## 命令行信封

- 顶层键固定为 `schema_version`、`ok`、`command`、`data`、`error`、`meta`、`warnings` 共 7 个。状态字段取值为 `ok` 或 `error`。
- 字段缺失视为契约错误。
- 本页不规定 `meta` 内字段扩展，未钉定的部分以运行时为准。

## 协议信封

- 版本恒为 1，状态取值为 `ok`、`error`、`pending`、`needs_confirmation` 四类，请求标识长度上限为 128。
- 未知方法被拒绝。
- 本页不规定标识生成规则。

## 版本单一来源

- 所有版本钉与根 `VERSION` 文件一致，不一致由守卫拦截。
- 版本号须匹配数字三段形状。
- 本页不规定发版节奏。

## 新增源文件登记

- 生产源清单须显式登记；用通配批量纳入不算登记。
- 清单与磁盘的 `.cpp` 集合须逐项相等。
- 本页不规定登记所用清单的写法。

## 工具命名

- 工具名只含小写字母、数字与下划线，且首段在允许词首集合内（共 67 个词首）。词首按第一个下划线切分。
- 本页不规定词首集合的增补流程，未钉定的部分以运行时统计为准。工具面约定见[工具面约定](tool_surface_conventions.md)。
