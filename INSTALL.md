# Install Game Develop Autopilot

> **For AI agents:** read the raw file, not the rendered GitHub page:
> `https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/master/INSTALL.md`.
> Follow the agent flow below before running any command.

Game Develop Autopilot (GDA) provides a CLI, an editor plugin and optional skill books:

- **Editor plugin** — a GDExtension that runs inside the Godot editor and makes the project reachable from the CLI. It is installed per Godot project.
- **`gda` CLI** — discovers the plugin's local instance and runs operations as composed commands that print a JSON envelope. The default installation places it inside each Godot project; an explicit global installation remains available.
- **Skill books** — optional Agent Skills that teach an AI client the GDA calling protocol. Project installations include project-local skills by default; global installation and scope choices remain available.

GDA does **not** install Godot itself. A Godot 4.7+ editor must already be available.

---

## 中文速览

- 推荐路径：在 Godot 工程根目录执行一键脚本，默认将 CLI、插件和技能书安装到当前项目，无需修改 PATH，也不写入全局 GDA 目录。全局安装需显式指定 `--scope global`。
- 全局技能目录：`~/.agents/skills`（Windows：`%USERPROFILE%\.agents\skills`）。
- 项目级技能目录：`<project>/.agents/skills`。
- 项目安装默认带项目内技能书，可用 `--no-skills` 跳过或显式选择全局技能；Agent 应在安装前确认范围，并推荐项目级。
- 未找到 Godot 工程时默认安装失败且不写入文件；传入 `--project <工程目录>` 或明确选择全局安装。
- 在图形编辑器中打开场景。用 `gda get --scene --help` 查看目标用法，再用 `gda get --scene . --property name` 核对根节点名称。
- 退出码是六态：`0` 成功、`1` 操作失败、`2` 传输/环境失败、`3` 用法错误、`4` 需要确认（未确认则失败）、`130` 中断；见 [CLI 参考](docs/wiki/modules/cli.md)。
- 技能书为 25 个 Markdown 文件（7 册技能书的 SKILL.md + 18 篇 references/assets 下的 .md 文件），无 recipes 目录。
- 不要用 `--headless` 验证：无窗口编辑器模式下插件会禁用 UI 与 IPC 实例登记。
- 详细的手动安装、源码构建、CLI 连接与排错见下文英文正文。

---

## Requirements

| Item | Requirement |
|---|---|
| Godot | 4.7 or newer, graphical editor session |
| OS | Windows x64, Linux x64 (glibc or musl), macOS arm64 or x64 |
| Network | GitHub Releases access for the one-click and manual paths |
| Shell | PowerShell 5.1+ on Windows; bash on macOS/Linux |
| Build from source | Git, CMake 3.28+, C++17 compiler, optional Ninja; Bun 1.4+ only for devtools and guards |

The plugin and the CLI should come from the same release. Unless you deliberately need a mixed version, install both from the same tag.

---

## For AI agents — read this first

You are installing GDA into a Godot project on this machine.

### Step 1 — Find the target project

1. If the current working directory contains `project.godot`, use the current directory.
2. Otherwise, walk up from the current directory and use the nearest ancestor containing `project.godot`.
3. Otherwise, use an absolute path explicitly supplied by the user.
4. Otherwise, **stop and ask** for the absolute path. Do not guess, do not scan sibling directories, and do not create a new project.

Resolve the path and confirm the file is a regular file, not a directory.

### Step 2 — Find Godot

Run `godot --version` or `godot4 --version`. If neither is on `PATH`, run the editor executable by its full path with `--version`. Do not install Godot yourself.

### Step 3 — Ask about skill books

Confirm the installation scope before installing. The recommended default is a project installation, including project-local skill books.

> Install GDA and its skill books inside this project (`<project>/.agents/skills`), install the CLI globally for use across projects, or skip skill books?

- Project (default): omit `--scope` (or pass `--scope project`); skills go to `<project>/.agents/skills` unless `--no-skills` is supplied.
- Global tools: pass `--scope global`; add `--skills` only when the user also wants global skills in `~/.agents/skills`.
- A global CLI with project-only skills is valid: combine `--scope global` with `--skills-project`.

Never silently overwrite another scope. In non-interactive sessions without an explicit choice, use project scope inside a Godot project; outside one, stop and report rather than installing globally.

### Step 4 — Install

For skill books, run the local script from the matching source tree as shown in [B3](#b3--install-skill-books). Otherwise use [Option A](#option-a--one-click-script-recommended).

- macOS/Linux: `scripts/install.sh`
- Windows: `scripts/install.ps1`

Pass the project path explicitly even if the script could auto-detect it. This makes the result deterministic.

If the one-click script fails because of network or checksum, fall back to **Option B — Manual install from GitHub Releases**. Releases before 0.3.3 are not supported for plugin install; upgrade or use **Option C**. If the user asked to build from source or needs a custom build, use **Option C**.

### Step 5 — Verify before reporting

Run the verification commands in [Verify the installation](#verify-the-installation). Do not report success based only on an installer exit code.

### Rules

- Never use `sudo`, an elevated PowerShell, or administrator rights.
- Never expose the GDA IPC endpoint beyond loopback; never proxy or forward it. There is no HTTP port service.
- Verify the installation with read-only scene and class queries. Do not pass `--confirm` during installation.
- Do not hand-write HTTP requests; use the CLI commands over the local IPC endpoint instead.
- Do not use `--headless` for installation verification. The plugin disables the UI and IPC registration when the editor has no drawable window.
- Modify only `addons/game-develop-autopilot`, the project `.gda/` directory, and the selected skill directory. Do not rewrite Godot project files or user-level GDA configuration.
- If a step fails, report the command, exit code, and the relevant output. Do not silently skip a failed check.
- If the user asked for a specific release, pin `--version <version>`; otherwise use the latest release.

### Final report

Include:

- Which install path was used (one-click, manual release, or source build).
- Installed CLI version and path.
- Project path and plugin path.
- Skill scope and skill directory, or “skipped”.
- The selected backend from `gda driver status` and the result of a read command such as `gda get --scene . --property name`.
- Every command that failed, with its exit code.
- Any remaining risk (for example, the release predates 0.3.3 and cannot install the plugin).

---

## Option A — One-click script (recommended)

### macOS / Linux

Run from the Godot project root:

```bash
curl -fsSL https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/0.4.1/scripts/install.sh \
  | bash -s -- --version 0.4.1 --project "$PWD"
```

For optional skill books, use the local script in [B3](#b3--install-skill-books).

### Windows PowerShell

```powershell
& ([scriptblock]::Create((irm https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/0.4.1/scripts/install.ps1))) `
  -Version 0.4.1 -Project (Get-Location).Path
```

For optional skill books, run the local PowerShell script in [B3](#b3--install-skill-books).

If you prefer to review the script before running it:

```powershell
$script = Join-Path $env:TEMP "gda-install.ps1"
irm https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/0.4.1/scripts/install.ps1 -OutFile $script
notepad $script
& $script -Version 0.4.1 -Project (Get-Location).Path
```

### What the script does

1. Resolves the latest GitHub Release, or uses `--version` when supplied.
2. Downloads the `gda` binary for the current OS and CPU.
3. Verifies it against the release's `sha256sums.txt`.
4. Defaults to project scope: installs the CLI to `<project>/.gda/bin`, with cache and installation metadata under `<project>/.gda/`. It never edits `PATH` in project scope.
5. Detects the Godot project from `--project`, `GDA_PROJECT`, the current directory, or the nearest ancestor with `project.godot`.
6. Installs the plugin into `<project>/addons/game-develop-autopilot` unless `--no-plugin` is set.
7. Installs project-local skill books into `<project>/.agents/skills` unless `--no-skills`, `--skills`, or `--skills-project` overrides that choice.

If no project is found, the default command fails without writing anything. Choose `--scope global` explicitly for a machine-wide CLI; a global CLI still installs the plugin into its target project. Legacy explicit `--prefix` defaults to global scope for compatibility.

### Flags

| Flag | Meaning |
|---|---|
| `--version <version>` | Install a specific release; accepts `0.4.1` or `v0.4.1` |
| `--scope project\|global` | Installation scope. Default is `project`; `global` is explicit and keeps the existing user-directory layout |
| `--prefix <dir>` | CLI install directory for global/custom installation; not allowed with project scope |
| `--archive <path>` | Use a local release asset or a directory containing it |
| `--project <dir>` | Godot project directory; must contain `project.godot` |
| `--skills` | Install skill books globally to `~/.agents/skills` |
| `--no-skills` | Skip skill books even when project scope would install them locally |
| `--skills-project` | Install skill books only into `<project>/.agents/skills` |
| `--no-plugin` | Install the CLI only; skip the plugin even if a project is found |
| `--no-path` | Do not modify the user `PATH` |
| `--skip-checksum` | Allow a listed asset to be absent from `sha256sums.txt`; a missing or undownloadable checksum manifest still fails, and mismatches still fail |
| `--dry-run` | Print the planned actions without installing |

PowerShell uses the same names with `-Version`, `-Prefix`, `-Archive`, `-Project`, `-Scope`, `-Skills`, `-SkillsProject`, `-NoSkills`, `-NoPlugin`, `-NoPath`, `-SkipChecksum`, and `-DryRun`. `--no-path` is accepted but project scope never touches `PATH`.

### Version compatibility

- The plugin path requires **0.3.3 or newer**. That release includes `addons.zip` in `sha256sums.txt` and writes a standard ZIP that Windows `Expand-Archive`, bsdtar, and `unzip` can open.
- On 0.3.2 and older, `sha256sums.txt` only covers the CLI binaries and the `addons.zip` archive was produced by the old packager. Those releases are not supported for plugin install; upgrade to 0.3.3+ or build from source.
- The script tries both `v<version>` and `<version>` tag forms, so releases tagged either way work.

---

## Option B — Manual install from GitHub Releases

Use this path when the one-click script is unavailable, when you need a specific version, or when the CLI cannot download the plugin archive.

### B1 — Install the `gda` CLI

Open the latest release:

`https://github.com/jesspig/Game-Develop-Autopilot/releases/latest`

Download the asset for this machine:

| OS / CPU | Asset |
|---|---|
| Windows x64 | `gda-<version>-windows-x64.zip` |
| Linux x64, glibc | `gda-<version>-linux-x64.tar.gz` |
| Linux x64, musl | `gda-<version>-linux-x64-musl.tar.gz` |
| macOS Apple Silicon | `gda-<version>-macos-arm64.tar.gz` |
| macOS Intel | `gda-<version>-macos-x64.tar.gz` |

Also download `sha256sums.txt` from the same release.

Verify the archive:

```bash
# Linux
grep "gda-<version>-linux-x64.tar.gz" sha256sums.txt | sha256sum -c -

# macOS
grep "gda-<version>-macos-arm64.tar.gz" sha256sums.txt | shasum -a 256 -c -
```

```powershell
# Windows PowerShell
$asset = "gda-<version>-windows-x64.zip"
$line = (Select-String -Path sha256sums.txt -Pattern ([regex]::Escape($asset)) | Select-Object -First 1)
if (-not $line) { throw "$asset is not listed in sha256sums.txt" }
$expected = $line.Line.Split()[0]
$actual = (Get-FileHash $asset -Algorithm SHA256).Hash.ToLower()
if ($expected -ne $actual) { throw "checksum mismatch: $asset" }
```

Extract and install:

```bash
# macOS / Linux
tar -xzf gda-<version>-<platform>.tar.gz
chmod +x gda
mkdir -p ~/.game-develop-autopilot/bin
mv gda ~/.game-develop-autopilot/bin/gda
export PATH="$HOME/.game-develop-autopilot/bin:$PATH"
gda --version
```

```powershell
# Windows PowerShell
Expand-Archive -Path gda-<version>-windows-x64.zip -DestinationPath $env:TEMP\gda-cli -Force
New-Item -ItemType Directory -Force -Path "$HOME\.game-develop-autopilot\bin" | Out-Null
Move-Item -Force "$env:TEMP\gda-cli\gda.exe" "$HOME\.game-develop-autopilot\bin\gda.exe"
$env:Path = "$HOME\.game-develop-autopilot\bin;$env:Path"
gda --version
```

macOS: clear the quarantine attribute only after the checksum matches:

```bash
xattr -d com.apple.quarantine ~/.game-develop-autopilot/bin/gda
```

Windows: if SmartScreen marked the downloaded ZIP, right-click the ZIP, choose Properties, and unblock it before extracting.

### B2 — Install the editor plugin

Download `addons.zip` and `sha256sums.txt` from the same release and verify the archive before extracting:

```bash
# macOS / Linux
curl -fL -o addons.zip https://github.com/jesspig/Game-Develop-Autopilot/releases/latest/download/addons.zip
curl -fL -o sha256sums.txt https://github.com/jesspig/Game-Develop-Autopilot/releases/latest/download/sha256sums.txt
grep '  addons.zip$' sha256sums.txt | sha256sum -c -
unzip -o addons.zip -d "<project>"
```

```powershell
# Windows PowerShell
Invoke-WebRequest -Uri "https://github.com/jesspig/Game-Develop-Autopilot/releases/latest/download/addons.zip" -OutFile addons.zip -UseBasicParsing
Invoke-WebRequest -Uri "https://github.com/jesspig/Game-Develop-Autopilot/releases/latest/download/sha256sums.txt" -OutFile sha256sums.txt -UseBasicParsing
$line = (Select-String -Path sha256sums.txt -Pattern '  addons\.zip$' | Select-Object -First 1)
if (-not $line) { throw 'addons.zip is not listed in sha256sums.txt' }
$expected = $line.Line.Split()[0]
$actual = (Get-FileHash addons.zip -Algorithm SHA256).Hash.ToLower()
if ($expected -ne $actual) { throw 'checksum mismatch: addons.zip' }
Expand-Archive -Path addons.zip -DestinationPath "<project>" -Force
```

A missing `sha256sums.txt` entry or a checksum mismatch must fail the install; do not bypass it. The ZIP roots at `addons/game-develop-autopilot`, so extract it at the project root. Verify:

```text
<project>/addons/game-develop-autopilot/game-develop-autopilot.gdextension
<project>/addons/game-develop-autopilot/game-develop-autopilot.dll       # Windows
<project>/addons/game-develop-autopilot/libgame-develop-autopilot.so     # Linux
<project>/addons/game-develop-autopilot/libgame-develop-autopilot.dylib  # macOS
```

macOS may quarantine the downloaded ZIP or library. If Godot cannot load the plugin, clear it after verifying:

```bash
xattr -dr com.apple.quarantine "<project>/addons/game-develop-autopilot"
```

### B3 — Install skill books

Download and extract the [0.4.1 source archive](https://github.com/jesspig/Game-Develop-Autopilot/archive/refs/tags/0.4.1.zip). Run one command from the extracted directory containing both `scripts/` and `skills/`. The release CLI archive contains only the executable. The local script installs the CLI and plugin as well as the selected skill books.

```bash
# Global tools and shared skills / 全局工具与全局技能
bash scripts/install.sh --version 0.4.1 --scope global --project "<project>" --skills

# Project-only (the default) / 仅当前项目（默认）
bash scripts/install.sh --version 0.4.1 --project "<project>" --skills-project
```

On Windows use `scripts/install.ps1 -Version 0.4.1 -Scope global -Project "<project>" -Skills` for global tools and skills, or omit `-Scope` with `-Project "<project>" -SkillsProject` for the project-local default. The current `gda` command surface has no separate skill-install command; do not look for one in `gda commands`.

Project installations include local skills by default. A global skill copy works inside a project installation because the skill resolves the target project's CLI first. Do not install both copies unless needed; some clients may discover duplicate skills.

---

## Option C — Build from source and install

Use this path for contributing, custom builds, or when release binaries are unavailable.

### C1 — Prerequisites

- Git with submodule support
- CMake 3.28+
- A C++17 compiler (Visual Studio 2022, clang, or GCC)
- Bun 1.4+ (devtools and guards only; the CLI binary itself needs no Bun at runtime)
- Optional: Ninja. Without Ninja, the devtools automatically use the `*-portable` CMake presets.
- Godot 4.7+ for verification

### C2 — Clone and build

```bash
git clone --branch 0.4.1 --recurse-submodules https://github.com/jesspig/Game-Develop-Autopilot.git
cd Game-Develop-Autopilot
bun install
bun run gda-dev-tools build --release
bun run gda-dev-tools package --preset release
```

If the repository was cloned without submodules:

```bash
git submodule update --init --recursive
```

The package step produces `dist/game-develop-autopilot-<version>.zip` for the host platform. Extract it into the target project:

```bash
unzip -o dist/game-develop-autopilot-<version>.zip -d "<project>"
```

```powershell
Expand-Archive -Path dist\game-develop-autopilot-<version>.zip -DestinationPath "<project>" -Force
```

Alternatively, deploy the built addon directly into an existing Godot project:

```bash
bun run gda-dev-tools deploy --release --project "<project>"
```

Verify the same files listed in B2.

### C3 — Install the CLI from the local build

The CLI is a single C++ binary; build the `gda_cli` target and put it on `PATH`:

```bash
cmake --preset release -DGDA_ENABLE_TESTS=OFF
cmake --build --preset release --target gda_cli
mkdir -p ~/.game-develop-autopilot/bin
cp build/release/gda ~/.game-develop-autopilot/bin/gda
chmod +x ~/.game-develop-autopilot/bin/gda
gda --version
```

On Windows the binary is `build\release\gda.exe`; copy it to `%USERPROFILE%\.game-develop-autopilot\bin\gda.exe` and run `gda.exe --version`.

To upgrade, follow the [upgrade procedure](#upgrade) and keep the CLI and plugin on the same release.

### C4 — Verify the source build

```bash
bun run gda-dev-tools build --debug --all && ctest --preset debug
```

The behavioral tests assert command contracts and editor state directly. To run only the guards, use `ctest --preset debug -L guard`.

A source build contains only the host platform library. Use the release pipeline when you need Windows, Linux, and macOS libraries in one package.

---

## Connect through the CLI

In a project installation the executable is `<project>/.gda/bin/gda.exe` on Windows and `<project>/.gda/bin/gda` on macOS/Linux. The examples below write `gda` for that resolved executable path; project commands do not require a `PATH` entry. Use the full local path, quote it when it contains spaces, and do not substitute a global CLI when the project installation is damaged.

1. Open your project in a **graphical** Godot editor session. The CLI does not start or stop editors.
2. Explore the CLI locally.

   ```bash
   gda --help
   gda get --help
   gda get --scene --help
   gda commands --format json
   gda driver status
   ```

   The help commands narrow the syntax from a verb to a target option. `gda commands --format json` gives automation the full grammar. `gda driver status` identifies the selected backend. These local checks can succeed even if the editor is unreachable. The resolved path must be the project executable, not a same-named global command.

3. Open a scene and verify its root name.

   ```bash
   gda get --scene . --property name
   ```

   Compare the returned name with the root in the scene tree. If multiple editors of the same project are open, select one with `--id`. A project-local CLI only accepts its own project; `--project` pointing elsewhere is rejected. The plugin publishes `endpoints.ipc` in `<project>/.gda/instances/*.json` for project installations, or `<gda_home>/projects/<project>/instances/*.json` for global installations.

The IPC endpoint is chosen and published by the plugin, not by the CLI. Never hardcode an endpoint from documentation or from another project; re-read the connection record after every editor restart.

Do not use `--headless` for this check. The plugin disables the UI and IPC instance registration when the editor has no drawable window.

---

## Verify the installation

Run these in order, using the resolved CLI path from the table above:

```bash
gda --version
gda commands --format json
gda driver status
gda list --class Node2D --what methods
gda get --scene . --property name
```

Expected:

- `gda --version` prints the installed version.
- `gda commands --format json` describes the supported verbs and target options.
- `gda driver status` reports the selected backend; the loopback IPC endpoint details (`endpoints.ipc`) are in the per-instance registration file.
- `gda list --class Node2D --what methods` returns reflected members from the live instance.
- `gda get --scene . --property name` returns the root name of the open scene.

If the read-only scene check cannot connect, open the project and a scene in the graphical editor and retry. If it still fails, check that the plugin directory exists and that the editor loaded the plugin.

---

## Upgrade

To upgrade to 0.4.1, close the editor and run this command from the project root. For another release, use its tag and matching version.

```bash
curl -fsSL https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/0.4.1/scripts/install.sh \
  | bash -s -- --version 0.4.1 --project "$PWD"
```

Project installs update only this project:

- Replaces `<project>/.gda/bin/gda[.exe]`, `<project>/.gda/cache/`, metadata and project-local skill books; it does not update a global CLI, global skills, or other projects.
- Replaces `<project>/addons/game-develop-autopilot`; the existing installer keeps the previous release in a hidden backup alongside addons.
- Back up edited skill files before updating. Reinstall from the matching release so skills and CLI stay aligned; a local toolkit must not silently fall back to the global version.
- Restart the editor and re-read the connection record in `<project>/.gda/instances/`.

A global installation uses `--scope global` and replaces the CLI under `~/.game-develop-autopilot/bin`. Upgrades never cross scopes automatically.

---

## Uninstall

1. Stop the editor for the project.
2. Remove the plugin:
   ```text
   <project>/addons/game-develop-autopilot
   ```
3. Remove the CLI, configuration and cache for the installed scope:
   ```text
   <project>/.gda/
   ~/.game-develop-autopilot/
   ```
4. Remove skill books for the scope you installed:
   ```text
   ~/.agents/skills/gda-*
   <project>/.agents/skills/gda-*
   ```
5. Remove any scripts or notes that hardcode a legacy port or IPC endpoint.
6. Remove `~/.game-develop-autopilot/bin` from the user `PATH` if you added it.

---

## Troubleshooting

| Symptom | Check | Fix |
|---|---|---|
| `gda: command not found` | Installation scope and actual executable | For project scope use `<project>/.gda/bin/gda` (`.exe` on Windows); no `PATH` change is needed. For an explicit global install use `~/.game-develop-autopilot/bin/gda` or add it to `PATH`. |
| Project CLI reports an invalid installation marker | `<project>/.gda/install.json` and `.gda/bin/gda[.exe]` | Reinstall the matching release into this project. Do not fall back to a global CLI or write data to the user directory. |
| Global CLI cannot find a project-local instance | CLI path and project scope | Run the executable under the target project `.gda/bin/`. Project CLI data and instance records are intentionally isolated from global storage. |
| Download fails with 404 | Release tag and asset name | Use the one-click script or `releases/latest`; the script tries both `v<version>` and `<version>` tags. |
| `checksum mismatch` | Downloaded archive and `sha256sums.txt` | Delete the cached archive and retry. Do not bypass the mismatch. |
| `addons.zip is not listed in sha256sums.txt` | Release version | Releases 0.3.2 and older are not supported for plugin install; upgrade to 0.3.3+ or build from source. |
| `no running Game Develop Autopilot instance` | Editor is open and graphical | Open the project in a graphical editor; the CLI has no command to start an editor. |
| Plugin missing | `addons/game-develop-autopilot/game-develop-autopilot.gdextension` | Re-run the one-click script with `--project "<project>"`, or extract `addons.zip` manually (B2). |
| GDExtension load error | Godot output panel and the library file name | Confirm the library matches the OS/CPU, clear the macOS quarantine attribute, and re-extract `addons.zip`. |
| `godot: command not found` | `godot --version` | Install a Godot 4.7+ editor or put it on `PATH`; the CLI does not locate or launch the editor executable. |
| macOS refuses to run `gda` | Quarantine attribute | Verify the checksum first, then `xattr -d com.apple.quarantine ~/.game-develop-autopilot/bin/gda`. |
| Windows SmartScreen warning | Zone identifier on the ZIP | Unblock the ZIP before extracting. |
| Stale endpoint or legacy port field | Per-instance registration file | Re-read the IPC connection record; do not hardcode a port. |
| Skill books are unavailable | Local `skills/gda-bootstrap/SKILL.md` | Run the installer from the extracted source archive as described in [B3](#b3--install-skill-books). |
| Headless editor has no IPC endpoint | Editor has no drawable window | Use a graphical editor session; `GDA_FORCE_HEADLESS` and headless mode disable the plugin UI and IPC registration. |

---

## Security

- The CLI reaches a loopback-only IPC instance. Never expose, proxy, or forward the endpoint; no HTTP port service exists.
- Only `get`, `list`, and `tree` can run without confirmation. Resource and managed targets always require `--confirm`.
- Keep installation checks read-only. Review the target and arguments before confirming each step of a [batch plan](docs/wiki/modules/cli.md).
- Verify downloaded archives against `sha256sums.txt` before installing.
- Prefer the official GitHub Releases. If you use a mirror, set `GDA_GITHUB_BASE` only to a source you trust.
- The CLI and plugin are installed in user directories; do not run the installers as root or administrator.
- The plugin does not install Godot or modify project files other than `addons/game-develop-autopilot`.