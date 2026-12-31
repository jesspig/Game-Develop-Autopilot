# Game Develop Autopilot

[![许可证](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
[![最新版本](https://img.shields.io/github/v/release/jesspig/Game-Develop-Autopilot)](https://github.com/jesspig/Game-Develop-Autopilot/releases)
[![构建状态](https://github.com/jesspig/Game-Develop-Autopilot/actions/workflows/ci.yml/badge.svg)](https://github.com/jesspig/Game-Develop-Autopilot/actions)
[![发布工作流](https://github.com/jesspig/Game-Develop-Autopilot/actions/workflows/release.yml/badge.svg)](https://github.com/jesspig/Game-Develop-Autopilot/actions/workflows/release.yml)
![Godot版本](https://img.shields.io/badge/Godot-4.7%2B-478CBF?logo=godotengine&logoColor=white)
![支持平台](https://img.shields.io/badge/platform-Windows%7CLinux%7CmacOS-lightgrey)
[![CLI](https://img.shields.io/badge/CLI-gda-原生-blue)](docs/wiki/modules/cli.md)

> **让 AI 代理通过本地引擎工程里的通用工具动作协议搭场景、试玩和排错。**

[English](README.md) | **简体中文** | [繁體中文](README.zh-TW.md) | [日本語](README.ja.md) | [한국어](README.ko.md)

Game Develop Autopilot（GDA）是通用本地工具调用协议，提供 **Godot GDExtension 后端**与 **Unity C# 编辑器后端**，通过单一本地 `gda` CLI 把实时工程暴露给 AI 代理。代理按后端自报的动作目录在引擎层操作，而不是只靠模拟点击界面。无需配置协议或端点：后端在本地登记工程，编辑器会话打开期间 CLI 即可发现。没有对外 SDK、没有 HTTP 服务，也不用把报错复制到聊天框。

![Demo 001](assets/demo-001.gif)

## 为什么用 GDA

- **引擎级控制，不依赖脆弱的 UI 自动化。** 通过原生 API 编辑场景与节点、修改属性、管理资源与脚本、检查编辑器状态。
- **试玩并调试运行中的游戏。** 发送输入、截图、执行 GDScript 求值、读取游戏进程日志。
- **零客户端配置。** 插件在本地登记工程，单一本地 `gda` CLI 自动发现；无需配置端口、协议、端点或服务器。
- **默认安全。** 仅环回/Unix socket、实例令牌认证、逐步确认 `--confirm`、日志脱敏、导出期拦截。
- **为代理而设计。** 按三段式先 `gda --help` 看阶段入口、`gda discover --instances` 选环回实例并用 `--backend` 与 `--instance` 固定目标，再用 `gda discover --format json`（或 `gda commands --format json`）取含 `cli_version` 的当前动作目录（`capabilities.get` 自报 `action × dimension × input_schema`），经 `gda <action> --help` 查 `confirmation` 后按目录校验并经 `program.run` 执行；每条命令输出统一 JSON 信封；内置技能书；支持 Claude Code、Cursor、Codex、OpenCode、Copilot 及任何能执行 CLI 的代理。

## 快速开始

需要受支持的编辑器会话：**Godot 4.7+** 图形界面会话（Godot 后端），或加载 C# 桥接源码的 **Unity Editor**（Unity 后端）。

1. **安装**——在工程根目录运行一键脚本，自动识别 Godot 或 Unity 工程（也可用 `--backend` 指定），一次安装 CLI、后端桥接与项目技能；手动安装与源码构建见 [INSTALL.md](INSTALL.md)。
   - macOS/Linux：

     ```bash
     curl -fsSL https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/0.4.3/scripts/install.sh \
       | bash -s -- --version 0.4.3 --project "$PWD"
     ```

   - Windows PowerShell：

     ```powershell
     & ([scriptblock]::Create((irm https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/0.4.3/scripts/install.ps1))) `
       -Version 0.4.3 -Project (Get-Location).Path
     ```

   脚本把 `gda` CLI 安装到 `.gda/bin/`、插件安装到 `addons/game-develop-autopilot/`、技能书安装到 `.agents/skills/`，全部位于当前 Godot 工程内；不修改 `PATH`，也不存在全局安装模式。安装会在工程 `.gitignore` 中加入 GDA 托管块，使 GDA 自身文件不被跟踪；未找到 Godot 工程时停止。详见 [INSTALL.md](INSTALL.md)。
2. **打开项目**——后端会登记工程并启动本地环回 IPC 端点（Godot 在 Windows 为环回 TCP、POSIX 为 Unix socket）。Godot 无头编辑器会话不会暴露工程；Unity 在 Editor 会话保持期间维持登记。
3. 打开场景，用解析后的 CLI 路径按三段式发现目标与目录（项目安装为 macOS/Linux `.gda/bin/gda`、Windows `.gda/bin/gda.exe`；下文 `gda` 指该路径）。先 `gda --help` 看阶段入口，`gda discover --instances` 查看环回登记并用 `--backend` 与 `--instance` 固定目标，再用 `gda discover --format json` 取动作目录、`gda <action> --help` 查 `input_schema` 与 `confirmation`，最后按通用形态 `gda <action> --backend NAME --instance ID --<dimension> TARGET --args JSON --confirm` 调用；只读动作无需 `--confirm`。
4. **提需求**——比如“创建一个能跑能跳的玩家角色，试玩一下并修掉看着不对的地方”。

## 安全说明

按当前目录的 `input_schema` 与 `confirmation` 逐项核对动作、维度、目标与 `--args` 后才加 `--confirm`；`CONFIRMATION_REQUIRED` 且 `request_sent=false` 表示未发送，输出默认脱敏。退出码六态 `0/1/2/3/4/130`，目录错误码 `21` 未知 action、`22` 未知 dimension、`23` 目录外参数、`24` 目录或实例代次失配。写入后另发只读请求读回同一目标；执行中断前已生效的写入可能保留，重试前先核对现场。 [安全契约](docs/wiki/security_contract.md)。

## 文档

- [INSTALL.md](INSTALL.md)——安装、Release 手动安装与源码构建。
- [docs/wiki/](docs/wiki/index.md)——架构、模块、测试与约定。
- [CLI 参考](docs/wiki/modules/cli.md)——命令、信封与退出码。
- [项目日志](docs/wiki/observability.md)——`.gda/logs/` 下的插件/CLI 操作日志、编辑器输出分段与调试器/游戏运行分段。
- [组合命令验证](docs/wiki/tool_surface_baseline.md)
- [技能书](docs/wiki/modules/skills.md) · [安装](INSTALL.md#b3--install-skill-books)

## 开发

Godot 后端用 CMake 基于 godot-cpp 构建，Unity 后端是 `unity/GdaUnityBridge/` 下的零依赖 C# 实现，CLI 是用 CMake 构建的单一 C++17 二进制（`--target gda_cli`）。使用仓库 devtools 构建、测试与打包；见 [docs/wiki/build.md](docs/wiki/build.md) 与 [tests/README.md](tests/README.md)。面向代理的仓库规则见 [AGENTS.md](AGENTS.md)。

## 许可证

MIT
