---
name: gda-command-composition
description: "构造 GDA 通用动作调用与组合程序。问参数怎么按目录拼、怎么引用上一步结果、怎么裁剪输出、怎么解析报错时使用。"
---

# 从目录拼出一次调用

> **工具入口：** 本文 `gda` 指目标工程的 CLI 路径，不是 PATH 命令。从当前目录上溯含 `project.godot` 或 `ProjectSettings/ProjectVersion.txt` 的工程根；目标工程有有效 `.gda/install.json` 时，Windows 用其 `.gda/bin/gda.exe`，macOS/Linux 用其 `.gda/bin/gda`；安装损坏或缺失就提示修复，不自动安装、不改 PATH，也不回退或改用别的 CLI。多项目各用各自已装工程的入口。先按 `gda --help` 走三段式：选后端与实例、发现当前动作目录、再按目录校验执行。

先用 `gda --help` 与 `gda discover --format json` 读取当前实例的目录根对象，核对 `cli_version`；后用 `gda discover --instances` 与 `--backend` / `--instance` 唯一选定目标。每轮重新发现目录，不缓存上轮结果，不硬编码动作名。

## 例：读取一个字段

1. 用 `gda discover --help` 确认发现入口，用 `gda discover --format json` 取得后端自报的动作目录，用 `gda discover --action <name>` 查目标动作的 `description`、`dimensions`、`input_schema` 与 `confirmation`。
2. 按 `input_schema` 选一个定位维度并填入目标值；只在 `confirmation` 要求时审阅后给 `--confirm`。可在未填完的调用末尾加 `--help` 查看下一步必填项，不会执行操作。
3. 用通用形态 `gda <action> --backend NAME --instance ID --<dimension> TARGET --confirm` 执行，检查统一信封中的 `ok`、`data` 与 `error`。布尔值 `false` 也可表示成功读到关闭状态，不能只看结果值判断成功。

## 按问题深入

- 不知道维度或参数类型时，按[类与实例反射](references/discovery-and-reflection.md)核对当前目录的 `input_schema`，按维度三层绑定，不凭记忆拼定位选项。
- 要把一个值同步给另一目标，按[参数与批量引用](references/construction-and-args.md)用 `$ref` 与 memory handle 构造参数；按目录确认门逐项审阅后才执行。
- 收到任务号、输出截断或报错时，按[等待与失败分类](references/failure-and-long-tasks.md)查原任务和已执行步骤。写后另发只读查询核对目标，不盲重发。
