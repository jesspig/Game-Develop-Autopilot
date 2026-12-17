---
type: wiki
title: "组合行为验收"
description: "从命令发现、对象反射、读写验证和失败路径检查组合行为。"
tags: [wiki, composition]
timestamp: 2026-12-17T23:40:00+08:00
resource: docs/wiki/tool_surface_baseline.md
---

# 组合行为验收

## 先验证连接

在图形编辑器中打开测试工程及场景。`gda driver status` 说明当前后端，`gda get --scene . --property name` 应返回当前根节点的名字。将返回值与场景树核对，避免对错误实例写入。

## 逐层验证

| 检查 | 方法 | 预期 |
| --- | --- | --- |
| 发现 | 依次运行 `gda --help`、`gda get --help`、`gda get --scene --help` | 从命令入口缩小到场景定位选项 |
| 反射 | `gda list --class Node2D --what methods` | 返回可检查的方法信息 |
| 确认 | 在隔离工程中尝试未确认的 `set` | 退出码为 4，回读原值不变 |
| 批量 | 按[命令行示例](modules/cli.md)提交写入和回读 | 逐步结果与场景实际值一致 |
| 预检失败 | 把引用放在绑定之前 | 拒绝计划，首步也未执行 |
| 执行失败 | 中间步骤定位不存在的节点 | 结果包含失败步骤，后续步骤不再执行 |

验证时记录所用动词、目标维度、成员或参数、确认条件和回读证据。测试层与复算方式见[测试体系](tests.md)。