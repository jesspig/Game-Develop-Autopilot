---
type: wiki
title: "组合操作"
description: "按本轮目录选择动作与维度，检查 input_schema 并按调用语义传入参数。"
tags: [wiki, composition]
timestamp: 2026-12-17T23:40:00+08:00
resource: docs/wiki/tool_surface_conventions.md
---

# 组合操作

## 先识别目标

协议不定义固定定位选项或对象路径语法。先 `gda discover --format json` 取得当前实例目录，再用 `gda discover --action <name>` 或 `gda <action> --help` 读取 `dimensions`（含 `target_required`）与 `input_schema`，按三层绑定选一个动作、一个已声明维度与对应目标：

`gda <action> --backend NAME --instance ID --<dimension> TARGET --confirm`

对象可能被释放，跨请求操作前应重新核对目标；编辑器态与运行态属于不同目标，不能互相代替取证。

## 再按目录传参

| 意图 | 依据 |
| --- | --- |
| 只读探测 | 目录标为不需确认的只读动作，按 `input_schema` 填目标维度 |
| 写入或执行副作用 | 目录标为 `confirmation` 必需，审阅后逐项加 `--confirm` |
| 复杂参数 | `--args` 或允许的临时参数文件，形状须匹配 `input_schema` |
| 快照与运行期请求 | 按动作目录的维度与取回规则分别处理，不混用标识 |

例如已按目录核对目标动作需确认且目标存在时，在 Bash 运行：

`gda <action> --backend NAME --instance ID --<dimension> TARGET --args JSON --confirm`

目录标为需确认的动作即使只查询信息也遵循确认门；环回登记以外的目标一律拒绝。

## 组合前序结果

在组合程序中用绑定名命名结果，后续步骤通过 `$ref` 或 memory handle 引用已声明的前序值，名称只在当前计划有效。具体输入与错误处理见[计划执行](tool_base_design.md)。
