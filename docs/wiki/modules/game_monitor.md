---
type: module
title: "游戏监视器行为"
description: "游戏监视器的可观察字段、监视文件轮转、游戏桥消息类别与编辑器与游戏进程边界等行为。"
tags: [wiki, modules, game_monitor]
timestamp: 2026-12-15T00:20:20+08:00
resource: docs/wiki/modules/game_monitor.md
---

# 游戏监视器行为

本页只述游戏监视器与游戏桥消息的可观察行为。游戏桥的监听登记见[入口与游戏桥契约](entry_runtime.md)。

## 监视状态字段


- 可观察字段为 `connected`、`active`、`session_id`、`path`、`frames`、`custom_count`，共 6 项。
- 未连接时 `connected` 为假。
- 本页不规定会话标识生成规则。

## 监视文件轮转上限


- 监视文件默认保留至多 24 个且总字节至多 2GiB，超限按修改时间由旧到新删除。
- 保留个数可由环境变量 `GDA_MONITOR_MAX_FILES` 覆写，总字节可由环境变量 `GDA_MONITOR_MAX_BYTES` 覆写。
- 本页不规定覆写的钳制范围。

## 在途请求记录登记的归属边界


- 在途请求记录登记的对象不是游戏监视缓冲，也不是监视文件。
- 本页不陈述该登记的容量数值，也不将其计入监视文件轮转。
- 超限时淘汰还是拒绝的语义未钉定（见 G-9），本页不发明，以运行时行为为准。
- 本页不规定该记录的内部字段。

## 游戏桥消息类别


- 游戏桥消息类别共 21 类，见游戏桥清单页的游戏桥条目，含 `ping`、`cancel`、`status` 三个控制类。
- 未知消息类被忽略或拒绝由桥侧决定，本页不预断。
- 本页不规定消息的内部结构。

## 编辑器与游戏进程边界

`gda watch --scene . --confirm` 获取编辑场景节点快照。游戏桥有独立的生命周期，编辑场景回读成功不能证明游戏进程已经接收输入或呈现对应画面。验证游戏运行态时应另行核对游戏桥的连接和会话标识。

## 按返回状态处理运行态请求

`exec --runtime` 使用非负会话 ID，必须显式确认。在 Bash 中可以先检查会话、日志和断点。请将示例中的 `0` 换成实际会话 ID。

```sh
gda exec --runtime 0 --args '{"op":"session"}' --confirm
gda exec --runtime 0 --args '{"op":"log","source":"editor"}' --confirm
gda exec --runtime 0 --args '{"op":"breakpoints","action":"list"}' --confirm
```

这些操作在编辑器内同步完成。成功时 `value.pending` 为 `false`，直接读取 `value.result`。日志来源还可以选 `plugin`。断点的 `set` 和 `clear` 操作绑定指定会话，执行前需核对目标。

发往游戏进程的请求异步执行。`value.pending` 为 `true` 时，用返回的正整数 `request_id` 调用 `get --runtime`，无需确认。若仍在等待，稍后用同一请求 ID 重查。最终结果只能取回一次，请保存响应。参见[脚本示例](cli.md)。
