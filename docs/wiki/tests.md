---
type: wiki
title: "测试体系与计数基线"
description: "测试层标签、注册计数、计数复算命令与黄金样本比对的权威数据页"
tags: [tests, baseline]
timestamp: 2026-12-15T00:20:20+08:00
resource: docs/wiki/tests.md
---

# 测试体系与计数基线

本页是测试计数的权威数据页：下述数值均为本轮实测值，每项给出可复算的命令形态。其他页面引用本页数值，不另行复写计数结论。

## 注册测试总数

以 `ctest --preset debug -N` 注册计数，测试总数本轮实测为 2330。分层标签计数之和须与该总数相等。测试执行时长不在本页钉定的范围内。

## 七层标签与分层计数

七个测试层标签为 `guard`、`unit`、`boundary`、`integration`、`cli_unit`、`cli_contract`、`gcp_contract`，Windows Debug 实测依次为 40、862、403、772、224、9、20。

| 标签 | 本轮实测计数 |
| --- | --- |
| `guard` | 40 |
| `unit` | 862 |
| `boundary` | 403 |
| `integration` | 772 |
| `cli_unit` | 224 |
| `cli_contract` | 9 |
| `gcp_contract` | 20 |

标签匹配须锚定全名，未锚定匹配会重叠计数。各层内部用例划分不在本页钉定的范围内。

## 组合标签

组合标签 `unit|boundary` 本轮实测为 1265，等于 `unit` 与 `boundary` 两层计数之和。组合计数不可代替分层计数，其他组合不在本页钉定的范围内。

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

## 数值核算总表

本节汇总三项数值：

| 条目 | 当前数值 |
| --- | --- |
| 生产别名 | 317 |
| 能力矩阵 | 568 catalog 行，564 域行 |
| add_library 源文件 | 171 |

## 测试库存守卫

测试库存守卫将总数、每一层与组合组三类数值逐项与基线数据比较，任一数值不等即失败。基线自身须先满足层数值之和等于总数，方可作为比较基准。失败报告的排版不在本页钉定的范围内。

## 守卫测试

守卫测试标签为 `guard`。源码守卫文件共 22 个 `.ts` 文件，其中含 2 个公共支撑文件；注册用例数 40 含自测用例。文件名计数包含支撑文件，而注册计数不计支撑文件，两者口径不可混用。各守卫的内部断言不在本页钉定的范围内。

## 测试预设过滤

测试预设 `unit`、`guard`、`cli` 只按对应标签过滤。`-L unit` 未锚定时会同时命中 `cli_unit` 标签，精确计数必须锚定。`release` 预设不注册调试层。并行度调优不在本页钉定的范围内。

## 分层运行

`unit`、`boundary`、`integration`、`guard` 四层各可独立运行并独立报告结果，任一层失败不影响其余层注册计数可查。全量门为裸 ctest，四层之间无强制运行次序。运行先后次序与重试策略不在本页钉定的范围内。

## 契约与黄金样本

命令行黄金比对基于 19 条样本行，新鲜构建的输出须与样本逐行一致（经归一化）。归一化替换绝对路径与时间戳。样本采集过程不在本页钉定的范围内。

构建与预设口径见[构建、部署、打包与流水线](build.md)，命令行契约见[命令行载体契约](modules/cli.md)。
