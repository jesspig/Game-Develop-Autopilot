# Game Develop Autopilot

[![License](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
[![Release](https://img.shields.io/github/v/release/jesspig/Game-Develop-Autopilot)](https://github.com/jesspig/Game-Develop-Autopilot/releases)
[![Build](https://github.com/jesspig/Game-Develop-Autopilot/actions/workflows/ci.yml/badge.svg)](https://github.com/jesspig/Game-Develop-Autopilot/actions)
[![Release workflow](https://github.com/jesspig/Game-Develop-Autopilot/actions/workflows/release.yml/badge.svg)](https://github.com/jesspig/Game-Develop-Autopilot/actions/workflows/release.yml)
![Godot](https://img.shields.io/badge/Godot-4.7%2B-478CBF?logo=godotengine&logoColor=white)
![Platform](https://img.shields.io/badge/platform-Windows%7CLinux%7CmacOS-lightgrey)
[![CLI](https://img.shields.io/badge/CLI-gda-native-blue)](docs/wiki/modules/cli.md)

> **Give your AI agent access to the Godot scene you are editing.**

**English** | [简体中文](README.zh-CN.md) | [繁體中文](README.zh-TW.md) | [日本語](README.ja.md) | [한국어](README.ko.md)

Game Develop Autopilot (GDA) runs inside the Godot editor as a **GDExtension plugin**. Its local `gda` CLI lets an agent inspect the current scene, edit nodes, work with resources, and run GDScript. The plugin registers each open project locally so the CLI can connect without manual endpoint setup.

![Demo 001](assets/demo-001.gif)

## Why GDA

- **Inspect the actual project.** Query the class or instance for its properties, methods, and signals before choosing an operation.
- **Combine operations.** Submit multiple steps in one request with `gda --batch`. Later steps can use objects and values returned by earlier ones.
- **Check the result.** Read a property back after a change and compare it with the intended value. The CLI reports results and errors as JSON.
- **Control access.** The plugin uses a local endpoint, per-instance authentication, explicit confirmation, log redaction, and an export guard.

## Quick start

Requires **Godot 4.7+** and a graphical editor session.

1. **Install** — run the one-click script from your Godot project root, or follow [INSTALL.md](INSTALL.md) for the manual release and source-build paths.
   - macOS/Linux:

     ```bash
     curl -fsSL https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/0.4.1/scripts/install.sh \
       | bash -s -- --version 0.4.1 --project "$PWD"
     ```

   - Windows PowerShell:

     ```powershell
     & ([scriptblock]::Create((irm https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/0.4.1/scripts/install.ps1))) `
       -Version 0.4.1 -Project (Get-Location).Path
     ```

   The script installs the `gda` CLI to `.gda/bin/`, the plugin to `addons/game-develop-autopilot/` and skill books to `.agents/skills/` inside the current Godot project. It does not change `PATH` or install anything globally; GDA has no global installation scope. It also adds a managed block to the project `.gitignore` so its own files stay untracked. If no Godot project is found, stop. See [INSTALL.md](INSTALL.md) for manual and source-build paths.
2. **Open your project** — in a graphical editor session the plugin registers the project and starts a local IPC endpoint (loopback TCP on Windows, Unix socket on POSIX). Headless/cmdline editor sessions do not expose the project.
3. **Open a scene** and run the following commands with the resolved CLI path. For a project install that is `.gda/bin/gda` on macOS/Linux and `.gda/bin/gda.exe` on Windows; examples below write `gda` for that path. The first three explain how to select a target. The last one reads its name from Godot.

   ```sh
   gda --help
   gda get --help
   gda get --scene --help
   gda get --scene . --property name
   ```

4. **Try a read-only plan.** In Bash, bind the scene root and reuse it in the next step. Both steps travel in one request.

   ```bash
   gda --batch <<'JSONL'
   ["get","--scene",".","--as","root"]
   ["get","--memory","root","--property","name"]
   JSONL
   ```

For automation, `gda commands --format json` describes the command syntax and `gda driver status` reports the selected backend. See the [CLI reference](docs/wiki/modules/cli.md) for a write and read-back example.

## Safety notes

Review each target and its arguments before adding `--confirm`. Only `get`, `list`, and `tree` can run without confirmation, and both `--resource` and `--managed` always require it. An execution error stops later steps. Check the current state before retrying because earlier writes can persist. See the [security contract](docs/wiki/security_contract.md).

## Documentation

- Pinned source ref: github:jesspig/Game-Develop-Autopilot#0.4.2-dev — install the matching `gda` release binary from that tag, or build from source; see [INSTALL.md](INSTALL.md).
- [INSTALL.md](INSTALL.md) — install, manual release, and source build.
- [docs/wiki/](docs/wiki/index.md) — architecture, modules, tests, and conventions.
- [CLI reference](docs/wiki/modules/cli.md) — commands, envelopes, and exit codes.
- [Project logs](docs/wiki/observability.md) — per-project plugin/CLI operations, editor output segments, and debugger/game run segments under `.gda/logs/`.
- [Composition checks](docs/wiki/tool_surface_baseline.md) — discovery, confirmation, execution, and read-back.
- [Skills](docs/wiki/modules/skills.md) — [install from the matching source tree](INSTALL.md#b3--install-skill-books).

## Development

The plugin builds with CMake against godot-cpp; the CLI is a single C++17 binary built with CMake (`--target gda_cli`). Build, test, and package with the repo devtools; see [docs/wiki/build.md](docs/wiki/build.md) and [tests/README.md](tests/README.md). Agent-facing repository rules are in [AGENTS.md](AGENTS.md).

## License

MIT
