---
type: wiki
title: "命令行载体契约"
description: "命令行动词、引用维度、后端、退出码、清单与全局选项的契约说明"
tags: [cli, contract]
timestamp: 2026-12-15T00:20:20+08:00
resource: docs/wiki/modules/cli.md
---

# 命令行载体契约

本页说明命令行载体的动词、引用、后端、退出码与清单契约。计数结论以本页各节为准；测试层计数以[测试体系与计数基线](../tests.md)为准，本页不复写。

## 动词清单

动词共 11 个：`get`、`set`、`list`、`call`、`signal`、`tree`、`resource`、`file`、`exec`、`txn`、`watch`。未知动词为用法错误。动词的实现分工不在本页钉定的范围内。

## 高风险动词与确认门

`set`、`call`、`signal`、`exec`、`txn` 共 5 个高风险动词须走确认门，其余 6 个动词不设确认门。确认的交互形式不在本页钉定的范围内；强行类开关能否替代确认，只以[安全契约](../security_contract.md)的 confirm 条件为准。

## 引用维度与调用计划

引用维度共 12 个：`scene`、`resource`、`object-id`、`memory`、`class`、`singleton`、`monitor`、`group`、`logs`、`debugger`、`docs`、`process`。调用计划须含 `backend`、`verb` 与 `ref` 三要素；缺要素时给出指出缺失项的错误。各维度的值域不在本页钉定的范围内。

## process 工具分发

`call` 动词支持 `--process <tool>`：将 `--args` 的 JSON 对象作为已注册工具的扁平参数，经 `call.start` 直接分发到该工具；`--args-file` 的对象字段补充或覆盖参数，`--confirm` 始终写入确认参数。未提供 `--args` 时参数为空对象，非对象 `--args` 为用法错误。该通路可到达工具面中注册的游戏运行态工具（如 `get_game_state`、`get_game_ui`、`game_input`、`game_script`、`get_game_evidence`、`get_game_log_entries`），不向游戏进程注册新端点。`--process` 仅对 `call` 生效，其他动词仍按不支持处理；`driver describe` 的可解维度列表不变。

## 驱动子命令

`driver` 下共 4 个子命令：`list`、`describe`、`status`、`use`。

- `use` 无参数或未知后端为用法错误。
- `status` 报告默认后端。
- 未知子命令提示期望清单。

驱动的内部转发不在本页钉定的范围内。

## 后端面

仅 1 个后端 `godot` 为默认后端。环境变量 `GDA_BACKEND` 可选其名，未知后端被拒绝，后端清单只有一个元素。未来后端不在本页钉定的范围内。

## 退出码

退出码共 6 类：

| 退出码 | 含义 |
| --- | --- |
| 0 | 成功 |
| 1 | 工具失败 |
| 2 | 传输失败 |
| 3 | 用法错误 |
| 4 | 需确认 |
| 130 | 中断 |

协议错误码到退出码有固定映射表。错误文案不在本页钉定的范围内。

## 清单计数

顶层可达组含 `driver` 组与 11 个动词；组合清单 `commands` 与契约 `actions` 同为该 11 个动词；`flag_migrations` 含 `--tool` 到 `--backend` 与 `--json` 到 `--format json` 两条。清单的 `flags` 数组含重复项，不作计数依据。清单的版本演进不在本页钉定的范围内。

## 全局选项

全局选项表共 60 项，含布尔型与字符串型两类。`--include` 与 `--tag` 可重复出现，`--port` 为已退役选项；未声明选项被拒绝。各选项的完整语义矩阵不在本页钉定的范围内。

## 特殊选项行为

特殊选项行为如下：

- `--format json` 为统一输出格式开关。
- `--pretty` 与 `--raw` 为输出变体。
- `--confirm` 为布尔确认开关。
- `--force-stop`、`--force-any`、`--force-clear`、`--force-install` 为强行类开关。

强行类开关与 `--confirm` 是不同开关；能否替代确认只以[安全契约](../security_contract.md)的 confirm 条件为准，不以本页文字另行推定。强行开关的内部作用域不在本页钉定的范围内。

## 黄金样本

清单命令 15 条，即 11 个动词加 `driver` 四个子命令；样本 19 行含错误路径 7 行。样本跳过 6 条高代价命令，并推迟 1 条确认样本；跳过项须在清单中留痕。样本的采集命令不在本页钉定的范围内。

## 版本查询

`--version` 输出的版本与根 `VERSION` 一致。子命令错误不得伪装为成功信封。帮助文本的措辞不在本页钉定的范围内。

## 目标选择参数

`--project`、`--id`、`--socket` 三类参数决定连接哪个实例，缺失时按登记表自动选择。指定不存在实例为传输类错误。选择算法的平局规则不在本页钉定的范围内。

测试计数见[测试体系与计数基线](../tests.md)，构建入口见[构建、部署、打包与流水线](../build.md)。
