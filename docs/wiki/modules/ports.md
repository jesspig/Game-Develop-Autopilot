---
type: module
title: "端点与实例登记契约"
description: "项目级 .gda 目录、安装标记、工程实例登记文件、端点条目与套接字路径等可观察契约。"
tags: [wiki, modules, ports]
timestamp: 2026-12-15T00:20:20+08:00
resource: docs/wiki/modules/ports.md
---

# 端点与实例登记契约

本页只述端点与实例登记的可观察契约。插件卸载或编辑器退出时的登记移除见[入口与游戏桥契约](entry_runtime.md)。

## 项目级目录

- 所有后端数据只写入目标工程根目录下的 `.gda`，目标工程由 `project.godot` 或 `ProjectSettings/ProjectVersion.txt` 标记识别。
- 工程缺少 `.gda/install.json` 或标记无效时插件与 CLI 明确失败，不回退用户主目录。
- 不存在全局安装根，也不从用户主目录枚举工程列表。

## 安装标记

- 项目标记位于 `<project>/.gda/install.json`。
- 标记须含 `schema_version` 为 1、`scope` 为 `project`，并可含 `version` 与 `components`。
- 手工安装与源码构建安装也须建立该标记，否则 CLI 与插件拒绝启动。

## 工程子目录

- 实例登记位于 `<project>/.gda/instances`。
- 运行态套接字位于 `<project>/.gda/run`。
- 项目配置位于 `<project>/.gda/config.json`，CLI 主目录位于 `<project>/.gda/cli`。
- CLI 可执行文件位于 `<project>/.gda/bin/gda` 或 `gda.exe`。

## 登记文件

- 每实例一份 `<instance_id 净化名>.json`，位于项目 `.gda/instances` 子目录。
- 插件目录记录为 JSON，必填字段为 `instance_id`、`pid`、`project_path`、`endpoints`、`gda_home`、`started_at` 与 `version`；核心写入不含 `backend`，`endpoints.ipc` 须为合法端点对象（见[端点条目](#端点条目)）。字段缺失或类型不符视为不可读而跳过。
- CLI 读取插件目录记录时，`backend` 缺省按 `godot` 处理，并兼容旧字段 `id`、`project` 与顶层 `port`。
- CLI 侧登记行为 JSONL，每行含 `instance_id`、`backend`、`host`、`port`、`project` 与 `updated_at`（失效标记可带 `stale`）；`host` 须为环回地址，`port` 为 1 到 65535 的整数。
- 本页不规定文件权限细节。

## 端点条目

- 端点描述含 `kind`、`host`、`port`、`token`、`version` 与 `pid`；`kind` 取值为 `unix`、`tcp`、`pipe`。
- `tcp` 条目须有 1 到 65535 的整数端口。
- 非法端点被跳过。
- 本页不规定 `pipe` 命名规则。

## 套接字路径

- Unix 套接字位于项目 `.gda/run` 目录，文件名模式为 `<工程名>-<8 位哈希>-<8 位随机后缀>.sock`。
- 总长超 99 字符时回退到无工程名前缀，回退后仍须唯一。
- 本页不规定随机后缀的字符表。
