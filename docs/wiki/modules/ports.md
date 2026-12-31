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
- 字段为 `instance_id`、`pid`、`project_path`、`started_at`、`version` 与 `backend`（`godot` 或 `unity`，缺省按 `godot` 处理），全为必填；端点信息见下。
- 字段缺失或类型不符视为不可读而跳过。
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
