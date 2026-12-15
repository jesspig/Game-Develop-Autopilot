---
type: module
title: "端点与实例登记契约"
description: "集中目录、主目录解析、工程子目录、实例登记文件、端点条目与套接字路径等可观察契约。"
tags: [wiki, modules, ports]
timestamp: 2026-12-15T00:20:20+08:00
resource: docs/wiki/modules/ports.md
---

# 端点与实例登记契约

本页只述端点与实例登记的可观察契约。插件卸载或编辑器退出时的登记移除见[入口与游戏桥契约](entry_runtime.md)。

## 集中目录


- 根目录名为 `.game-develop-autopilot`，位于按环境解析出的用户主目录之下。
- 主目录不可解析时登记整体失败。
- 本页不规定主目录的平台差异细节。

## 主目录解析优先序


- 显式覆写环境变量 `GDA_HOME` 优先，其次按 `HOME`、`USERPROFILE`、`APPDATA`、`XDG_DATA_HOME` 的平台候选回退。
- 覆写目录须通过形态校验与存在性校验。
- 本页不规定候选的完整回退链。

## 工程子目录


- 工程位于根目录下的 `projects` 目录，工程目录名为工程名净化后截断至 40 字符加连字符加 8 位路径哈希。
- 工程名为空时以路径基名为准。
- 本页不规定哈希算法。

## 登记文件


- 每实例一份 `<instance_id 净化名>.json`，位于工程目录的 `instances` 子目录。
- 字段为 `instance_id`、`pid`、`project_path`、`started_at`、`version`，全为必填。
- 字段缺失或类型不符视为不可读而跳过。
- 本页不规定文件权限细节。

## 端点条目


- 端点描述含 `kind`、`host`、`port`、`token`、`version` 与 `pid`；`kind` 取值为 `unix`、`tcp`、`pipe`。
- `tcp` 条目须有 1 到 65535 的整数端口。
- 非法端点被跳过。
- 本页不规定 `pipe` 命名规则。

## 套接字路径


- Unix 套接字位于根目录下的 `run` 目录，文件名模式为 `<工程名>-<8 位哈希>-<8 位随机后缀>.sock`。
- 总长超 99 字符时回退到无工程名前缀，回退后仍须唯一。
- 本页不规定随机后缀的字符表。
