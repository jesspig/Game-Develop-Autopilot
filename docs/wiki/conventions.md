---
type: wiki
title: "工程约定"
description: "日志分段与分类、命令行与协议信封、版本来源、源文件登记与组合约束的工程契约约定。"
tags: [wiki, conventions]
timestamp: 2026-12-19T15:30:00+08:00
resource: docs/wiki/conventions.md
---

# 工程约定

组合计划的验证见[行为验收](tool_surface_baseline.md)，测试分层见[测试体系](tests.md)。

## 日志分段与分类

项目日志按三类用途分开存储：操作日志（插件侧与 CLI 侧各自独立记录）、编辑器输出日志、调试器日志；目录布局、关联字段与读取示例见[项目级分段日志](observability.md)。旧版单一 `sessions/` 事件流和跨类别混写的口径不再适用。

插件侧操作日志的子类别为 `operation`、`transport`、`system`、`resource`；它们不是日志类型，也不是编辑器输出或调试器日志的类别。界面按日志类型切换视图，不再把类别当作跨流过滤项。

本页不规定日志正文格式或每段内部字段的全部扩展。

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

## 组合约束

CLI 与插件按 `src/composition/grammar.hpp` 解释同一份操作。修改动词、目标或成员参数时，同时核对帮助、计划序列化、插件预检与实际执行。见[组合操作](tool_surface_conventions.md)。
