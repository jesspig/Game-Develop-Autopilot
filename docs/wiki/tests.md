---
type: wiki
title: "测试体系与计数基线"
description: "测试层标签、注册计数、计数复算命令与黄金样本比对的权威数据页"
tags: [tests, baseline]
timestamp: 2026-12-15T00:20:20+08:00
resource: docs/wiki/tests.md
---

# 测试体系与计数基线

以当前构建的 CTest 注册结果为准。使用 `bun tests/guard/test_inventory_guard.ts --preset debug` 查看七层计数。

## 七层标签与分层计数

每个测试只能属于 `guard`、`unit`、`boundary`、`integration`、`cli_unit`、`cli_contract`、`gcp_contract` 中的一层。使用锚定的正则查询标签，避免 `unit` 同时匹配 `cli_unit`。

## 复算命令

总数与逐层计数的复算命令形态如下（计数命令为 `ctest --preset debug -N`，逐层为 `-L` 加锚定标签名）：

```text
ctest --preset debug -N
ctest --preset debug -N -L '^guard$'
ctest --preset debug -N -L '^unit$'
ctest --preset debug -N -L '^boundary$'
ctest --preset debug -N -L '^integration$'
ctest --preset debug -N -L '^cli_unit$'
ctest --preset debug -N -L '^cli_contract$'
ctest --preset debug -N -L '^gcp_contract$'
ctest --preset debug -N -L '^(unit|boundary)$'
```

逐层复算时须锚定标签全名；未锚定的计数会因标签包含关系重叠而不可直接相加。

## 测试库存守卫

守卫一次读取 CTest 的 JSON 清单，拒绝重复名称、缺少执行命令、层标签缺失或重叠，以及任一层低于平台下限。新增测试无需重写下限。退役测试前应核对删除的用例及保留的行为覆盖。

## 守卫测试

使用 `ctest --preset debug -N -L '^guard$'` 查看守卫及自测名单。

## 测试预设过滤

测试预设 `unit`、`guard`、`cli` 只按对应标签过滤。`-L unit` 未锚定时会同时命中 `cli_unit` 标签，精确计数必须锚定。`release` 预设不注册调试层。并行度调优不在本页钉定的范围内。

## 分层运行

`unit`、`boundary`、`integration`、`guard` 四层各可独立运行并独立报告结果，任一层失败不影响其余层注册计数可查。全量门为裸 ctest，四层之间无强制运行次序。运行先后次序与重试策略不在本页钉定的范围内。

## 契约与黄金样本

按[组合行为验收](tool_surface_baseline.md)检查命令发现、确认门、计划输入和失败后的回读。Unity C# 后端的跨语言协议一致性断言位于 `unity/GdaUnityBridge.Tests/`，独立于 CTest 注册，可通过 `dotnet` 或 Unity Editor 内的桥接自检运行；构建入口见[构建、部署、打包与流水线](build.md)。文档示例由 `bun tests/guard/wiki_guard.ts --root .` 校验，夹具用 `bun tests/guard/wiki_guard.ts --self-test` 执行。

构建与预设口径见[构建、部署、打包与流水线](build.md)，命令行契约见[命令行载体契约](modules/cli.md)。
