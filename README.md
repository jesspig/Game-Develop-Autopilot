# Game Develop Autopilot

[![License](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
[![Release](https://img.shields.io/github/v/release/jesspig/Game-Develop-Autopilot)](https://github.com/jesspig/Game-Develop-Autopilot/releases)
[![Build](https://github.com/jesspig/Game-Develop-Autopilot/actions/workflows/ci.yml/badge.svg)](https://github.com/jesspig/Game-Develop-Autopilot/actions)
[![Release workflow](https://github.com/jesspig/Game-Develop-Autopilot/actions/workflows/release.yml/badge.svg)](https://github.com/jesspig/Game-Develop-Autopilot/actions/workflows/release.yml)
![Godot](https://img.shields.io/badge/Godot-4.7%2B-478CBF?logo=godotengine&logoColor=white)
![Platform](https://img.shields.io/badge/platform-Windows%7CLinux%7CmacOS-lightgrey)
[![CLI](https://img.shields.io/badge/CLI-gda-native-blue)](docs/wiki/modules/cli.md)

> **Give your AI agent access to the local engine project you are editing.**

**English** | [简体中文](README.zh-CN.md) | [繁體中文](README.zh-TW.md) | [日本語](README.ja.md) | [한국어](README.ko.md)

Game Develop Autopilot (GDA) is a general local tool-invocation protocol with a **Godot GDExtension backend** and a **Unity C# Editor backend**. Its local `gda` CLI lets an agent discover each backend's self-reported action catalog and invoke catalog-validated actions. Each backend registers its open project locally so the CLI can connect without manual endpoint setup.

![Demo 001](assets/demo-001.gif)

## Why GDA

- **Inspect the actual project.** Query the class or instance for its properties, methods, and signals before choosing an operation.
- **Combine operations.** Submit multiple steps in one request through `program.run`. Later steps reference earlier results with a single-key `$ref` or a memory handle.
- **Check the result.** Read a property back after a change and compare it with the intended value. The CLI reports results and errors as JSON.
- **Control access.** The plugin uses a local endpoint, per-instance authentication, explicit confirmation, log redaction, and an export guard.

## Quick start

Requires a supported editor session: **Godot 4.7+** with a graphical session (Godot backend), or a **Unity Editor** with the C# bridge loaded (Unity backend).

1. **Install** — run the one-click script from the project root; it detects a Godot or Unity project (or accepts `--backend`) and installs the CLI, backend bridge and skill books. Manual release and source-build paths are in [INSTALL.md](INSTALL.md).
   - macOS/Linux:

     ```bash
     curl -fsSL https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/0.4.3/scripts/install.sh \
       | bash -s -- --version 0.4.3 --project "$PWD"
     ```

   - Windows PowerShell:

     ```powershell
     & ([scriptblock]::Create((irm https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/0.4.3/scripts/install.ps1))) `
       -Version 0.4.3 -Project (Get-Location).Path
     ```

   The script installs the `gda` CLI to `.gda/bin/`, the plugin to `addons/game-develop-autopilot/` and skill books to `.agents/skills/` inside the current Godot project. It does not change `PATH` or install anything globally; GDA has no global installation scope. It also adds a managed block to the project `.gitignore` so its own files stay untracked. If no Godot project is found, stop. See [INSTALL.md](INSTALL.md) for manual and source-build paths.
2. **Open your project** — the loaded backend registers the project and starts a local loopback IPC endpoint (loopback TCP on Windows, Unix socket on POSIX for Godot). Headless Godot editor sessions do not expose the project; Unity keeps the registration while its Editor session stays open.
3. **Open a scene** and run the following commands with the resolved CLI path. For a project install that is `.gda/bin/gda` on macOS/Linux and `.gda/bin/gda.exe` on Windows; examples below write `gda` for that path. The three-stage flow selects a loopback instance, discovers the current action catalog, then checks one action signature.

   ```sh
   gda --help
   gda discover --instances
   gda discover --format json
   gda <action> --help
   ```

4. **Try a catalog-validated call.** Pick a loopback instance with `gda discover --instances`, pin it with `--backend NAME --instance ID`, then check `dimensions`, `input_schema` and `confirmation` from `gda discover --format json` and `gda <action> --help` before invoking the generic form:

   ```sh
   gda <action> --backend NAME --instance ID --<dimension> TARGET --args JSON --confirm
   ```

   Multi-step programs use a single-key `$ref` or memory handle to reference earlier results and run through `program.run`; add `--confirm` only after reviewing the catalog confirmation rule.

For automation, `gda discover --format json` (or `gda commands --format json`) returns the current catalog root object with `cli_version` and `capabilities.get` self-reported `action × dimension × input_schema`. See the [CLI reference](docs/wiki/modules/cli.md) for a write and read-back example.

## Safety notes

Review the action, dimension, target and `--args` against the current catalog `input_schema` and `confirmation` before adding `--confirm`. `CONFIRMATION_REQUIRED` with `request_sent=false` means nothing was sent; output is redacted by default. Six exit codes: `0` success, `1` operation failure, `2` transport failure, `3` usage error, `4` confirmation required, `130` interrupted; catalog errors `21` unknown action, `22` unknown dimension, `23` out-of-catalog argument, `24` catalog or instance generation mismatch. An execution error stops later steps. Read back the same target before retrying because earlier writes can persist. See the [security contract](docs/wiki/security_contract.md).

## Documentation

- Pinned source ref: github:jesspig/Game-Develop-Autopilot#0.4.4-dev — development source pin tracked with VERSION; install commands above use the latest published stable release (0.4.3), or build from source; see [INSTALL.md](INSTALL.md).
- [INSTALL.md](INSTALL.md) — install, manual release, and source build.
- [docs/wiki/](docs/wiki/index.md) — architecture, modules, tests, and conventions.
- [CLI reference](docs/wiki/modules/cli.md) — commands, envelopes, and exit codes.
- [Project logs](docs/wiki/observability.md) — per-project plugin/CLI operations, editor output segments, and debugger/game run segments under `.gda/logs/`.
- [Composition checks](docs/wiki/tool_surface_baseline.md) — discovery, confirmation, execution, and read-back.
- [Skills](docs/wiki/modules/skills.md) — [install from the matching source tree](INSTALL.md#b3--install-skill-books).

## Development

The Godot backend builds with CMake against godot-cpp; the Unity backend is a zero-dependency C# implementation under `unity/GdaUnityBridge/`; the CLI is a single C++17 binary built with CMake (`--target gda_cli`). Build, test, and package with the repo devtools; see [docs/wiki/build.md](docs/wiki/build.md) and [tests/README.md](tests/README.md). Agent-facing repository rules are in [AGENTS.md](AGENTS.md).

## License

MIT
