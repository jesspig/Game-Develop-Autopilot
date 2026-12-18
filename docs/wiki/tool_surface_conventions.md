---
type: wiki
title: "组合操作"
description: "选择目标、检查成员并按调用语义传入参数。"
tags: [wiki, composition]
timestamp: 2026-12-17T23:40:00+08:00
resource: docs/wiki/tool_surface_conventions.md
---

# 组合操作

## 先识别目标

`--scene .` 指向当前编辑场景根节点。`--class Node2D` 用于查询类信息，`--object-id` 接受有效实例 ID。对象可能被释放，跨请求操作前应重新核对目标。

```sh
gda tree --scene .
gda list --scene . --what properties
gda list --class Node2D --what methods
gda get --scene . --property name
```

## 再选择成员

| 意图 | 参数 |
| --- | --- |
| 读取或修改属性 | `get --property` 或 `set --property` 配合 `--value` |
| 调用方法 | `call --method`，用 JSON 数组传递位置参数 |
| 发出信号 | `signal --signal`，用 JSON 数组传递信号参数 |
| 检查场景状态 | `watch --scene .` 获取快照 |
| 操作工程文件 | `file --resource` 配合 JSON 对象指定操作 |

例如已确认当前场景根节点为 Node 且需要调用其方法时，可在 Bash 运行 `gda call --scene . --method get_child_count --args '[]' --confirm`。方法即使只查询信息也遵循 `call` 的确认规则。资源与托管目标始终需要确认。

## 组合前序结果

在批量计划中用 `--as` 绑定结果。后续步骤可以通过 `--memory` 使用其中的对象标识，或用 `{"$ref":"root"}` 取出整个值。名称只在当前计划有效。具体输入与错误处理见[计划执行](tool_base_design.md)。
