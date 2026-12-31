---
type: wiki
title: "构建、部署、打包与流水线"
description: "构建预设、开发命令、部署、清理、打包与持续集成发布流水线的契约说明"
tags: [build, pipeline]
timestamp: 2026-12-15T00:20:20+08:00
resource: docs/wiki/build.md
---

# 构建、部署、打包与流水线

本页说明构建预设、开发流水线命令、部署、清理与打包的契约。测试层计数以[测试体系与计数基线](tests.md)为准，本页不复写其计数结论。

## 构建预设全集

配置预设共 6 个，其中隐藏基础预设 2 个，可发现预设 4 个：

| 类别 | 预设名 |
| --- | --- |
| 隐藏基础预设 | `base-debug`、`base-release` |
| 可发现预设 | `debug`、`debug-portable`、`release`、`release-portable` |

隐藏预设不可直接选用，预设继承细节不在本页钉定的范围内。

## 测试预设全集与并发上限

测试预设共 7 个，含 `unit`、`guard`、`cli`、`debug`、`debug-portable`、`release`、`release-portable`，各预设可按名调用；在构建与测试的预设口径中，构建预设为上述可发现的 4 个。测试预设执行并发上限为 8，本机缓存策略不在本页钉定的范围内。

## 预设选路

预设按以下规则选路：

| 条件 | 选用预设 |
| --- | --- |
| 本机存在 ninja | `debug` 或 `release` |
| 本机不存在 ninja | 对应的 `-portable` 回退预设 |

`-portable` 预设走平台默认生成器；生成器探测顺序不在本页钉定的范围内。使用多配置生成器时，产物落到配置子目录。开发命令配置时若本机存在 sccache 且未设置 `GDA_NO_SCCACHE`，自动以编译器启动器方式启用本地编译缓存。

## 开发命令总览

执行 `bun run gda-dev-tools --help` 查看开发命令和参数。

未知命令或未知参数以退出码 2 报错并打印用法；无参数调用时退出码也为 2。交互界面细节不在本页钉定的范围内。

## 命令参数约束

各命令的参数约束如下：

- `build` 的 `--release` 与 `--debug` 不可同时给出。
- `deploy` 与 `clean` 的 `--project` 可重复。
- `package` 的 `--libs-dir` 与 `--preset` 不可组合，且 `--preset` 只接受 `debug` 或 `release`。
- `test` 的 `--preset` 只接受 `debug` 或 `release`，且 `--single` 接正则。

缺参时给出期望一个参数的错误。参数解析内部结构不在本页钉定的范围内。

## harness 子命令

`harness` 子命令共 3 个：`setup`、`coverage`、`digest`。

- `setup` 须带 `--project`，且 `--project` 只可给一次。
- `coverage` 与 `digest` 须带 `--round`，且 `--round` 只可给一次。
- 未知子命令报错。

覆盖率计算方法不在本页钉定的范围内。

## 产物名

产物命名如下：

| 产物 | 文件名 |
| --- | --- |
| Windows 插件库 | `game-develop-autopilot.dll` |
| Linux 插件库 | `libgame-develop-autopilot.so` |
| macOS 插件库 | `libgame-develop-autopilot.dylib` |
| Windows 调试符号 | `game-develop-autopilot.pdb` |
| 命令行产物 | `gda`（Windows 带 `.exe`） |

产物名与版本无关，包名才带版本；链接参数不在本页钉定的范围内。Unity 后端源码位于 `unity/GdaUnityBridge/`，其独立 C# 一致性测试工程位于 `unity/GdaUnityBridge.Tests/`，二者独立于 CMake 产物，构建与执行使用 .NET 工具链或 Unity Editor。

## 部署目标与替换语义

Godot 后端的部署目标为目标工程的 `addons/game-develop-autopilot` 目录；Unity 后端由项目一键安装脚本从同一份 `addons.zip` 把 `unity/GdaUnityBridge/` 下的 C# 源码接入目标 Unity 工程的 `Assets/GdaUnityBridge/`。

- 部署成功时，目标目录整体替换为新产物。
- 部署失败时，原目录保持不动，且存在可恢复的备份。

备份目录名前缀为 `.game-develop-autopilot-backup-`，后接随机标识。暂存目录随机源与组装步骤不在本页钉定的范围内。

## 部署清单

部署清单文件为 `.gda-owned-files.json`。仅清单内自有文件被覆盖或删除；非自有条目原样保留并给出警告。缺清单时清理不删除任何插件文件。清单字段细节不在本页钉定的范围内。

## 清理命令

`clean` 删除目标工程的 `.godot` 缓存目录与清单内自有文件。任一删除失败则整体以非零退出。缓存目录其他内容不在本页钉定的范围内。

## 打包命令

`package` 将产物写入 `dist` 目录，包名模式为 `game-develop-autopilot-<版本>.zip`。包内含 `csharp_bridge` 下的全部 C# 桥源文件、`unity/GdaUnityBridge/` 下的全部 Unity 桥接源码、生成的 `.gdextension` 描述文件与可收集到的平台库，不含 `.pdb`；使用 `--libs-dir` 时须提供三平台库，缺任一平台库即失败，使用 `--preset` 时至少须提供当前平台库。zip 压缩级别不在本页钉定的范围内。

## 打包自检

`package-check` 只接受恰好一个 zip 路径参数，逐项核对包内文件与清单声明一致。路径不合法时拒绝。自检报告格式细节不在本页钉定的范围内。

## 源文件计数口径

运行 `bun tests/guard/source_manifest_guard.ts --list` 查看登记清单。CI 将它与 Git 跟踪的 `src/` 下全部 `.cpp` 路径逐项比对，新增和删除源文件都要同步构建清单。

## 持续集成与发布流水线

持续集成作业共 7 个：`docs-guards`、`changes`、`build`、`tests-linux`、`gcp-contract`、`cli-cpp`、`cli-sanitizers`。发布作业共 7 个：`validate`、`test`、`build`、`merge-macos`、`cli`、`cli-musl`、`package`。任一作业失败即整体流水线失败。

纯文档变更跳过的范围与发布作业内各步先后未钉定，以流水线定义为准；缓存命中策略与作业内部步骤不在本页钉定的范围内。

测试计数见[测试体系与计数基线](tests.md)，命令行载体契约见[命令行载体契约](modules/cli.md)，总览见[项目总览](overview.md)。
