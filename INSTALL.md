# Install Game Develop Autopilot

> **For AI agents:** read the raw file, not the rendered GitHub page:
> `https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/master/INSTALL.md`.
> Follow the agent flow below before running any command.

Game Develop Autopilot (GDA) is a general local tool-invocation protocol installed per project with one installer for both backends; it is non-invasive:

- **Backend bridge** — a Godot GDExtension at `<project>/addons/game-develop-autopilot`, or a self-contained Unity C# Editor bridge at `<project>/Assets/GdaUnityBridge`. The installer detects the project backend and places the bridge from the same verified `addons.zip`. Each self-reports its action catalog over a loopback IPC endpoint.
- **`gda` CLI** — a local executable at `<project>/.gda/bin/gda` (`.gda/bin/gda.exe` on Windows). It discovers loopback instances and runs catalog-driven actions through `program.run` that print a unified JSON envelope. There is no global CLI and no `PATH` change.
- **Skill books** — project-local Agent Skills at `<project>/.agents/skills` that teach an AI client the GDA calling protocol.
- **`.gitignore`** — the installer adds a managed block to the project `.gitignore` so GDA-managed files stay untracked. It ignores `.gda/`, `addons/game-develop-autopilot/`, installer temporary/backup files and the installed skill directories, and never ignores unrelated user files.

GDA does **not** install the editor itself. A Godot 4.7+ graphical editor (Godot backend) or a Unity Editor (Unity backend) must already be available. GDA has no global CLI, global skills, or machine-wide installation scope: if neither `project.godot` nor `ProjectSettings/ProjectVersion.txt` is found, stop.

---

## 中文速览

- 唯一安装形态：项目级安装；一键脚本按工程标记自动识别 Godot 或 Unity，把 CLI 装到 `.gda/bin/`、后端桥接装到 `addons/game-develop-autopilot/`（Godot）或 `Assets/GdaUnityBridge/`（Unity）、项目技能到 `.agents/skills/`，并写入 `.gda/install.json`；不使用全局 CLI/全局技能，不修改 `PATH`。
- 没有 Godot 或 Unity 工程时停止；不要扫描相邻目录或代用户新建工程。
- 项目根 `.gitignore` 会加入 GDA 托管块，精确忽略上述 GDA 文件、安装临时/备份与 6 个项目技能目录；不忽略用户其他文件。GDA 自己的文件都不提交；是否提交 `.gitignore` 改动由用户决定。
- 日志全部位于 `<project>/.gda/logs/`，并被 `.gitignore` 忽略：插件侧操作日志、CLI 侧操作日志、编辑器输出面板分段、调试器/游戏运行分段。读取方法见[日志](docs/wiki/observability.md)。
- 多项目按目标项目位置使用各自的 `.gda/bin/gda[.exe]`；以 `gda discover --instances` 查看环回登记，用 `--backend` 与 `--instance` 唯一选定目标，不跨项目复用登记。
- 在图形编辑器中打开场景。按三段式用 `gda --help` 看阶段入口、`gda discover --instances` 选环回实例、`gda discover --format json` 取当前动作目录、`gda <action> --help` 查 `input_schema` 与 `confirmation`，再按通用形态 `gda <action> --backend NAME --instance ID --<dimension> TARGET --args JSON --confirm` 核对目标。
- 退出码是六态：`0` 成功、`1` 操作失败、`2` 传输/环境失败、`3` 用法错误、`4` 需要确认（`CONFIRMATION_REQUIRED` 且 `request_sent=false` 表示未发送）、`130` 中断；目录错误码 `21` 未知 action、`22` 未知 dimension、`23` 目录外参数、`24` 目录或实例代次失配；见 [CLI 参考](docs/wiki/modules/cli.md)。
- 技能书为 20 个 Markdown 文件（6 册技能书的 SKILL.md + 14 篇 references/assets 下的 .md 文件），无 recipes 目录。
- Godot 后端不要用 `--headless` 验证：无窗口编辑器模式下插件会禁用 UI 与 IPC 实例登记；Unity 后端保持 Editor 会话不退出即可。
- 详细的手动安装、源码构建、CLI 连接与排错见下文英文正文。

---

## Requirements

| Item | Requirement |
|---|---|
| Godot backend | 4.7 or newer, graphical editor session |
| Unity backend | Unity Editor with C# compilation |
| Unity bridge sources | `unity/GdaUnityBridge/Protocol/` and `unity/GdaUnityBridge/Editor/` (from this repository) |
| OS | Windows x64, Linux x64 (glibc or musl), macOS arm64 or x64 |
| Network | GitHub Releases access for the one-click and manual paths |
| Shell | PowerShell 5.1+ on Windows; bash on macOS/Linux |
| Build from source | Git, CMake 3.28+, C++17 compiler, optional Ninja; Bun 1.4+ only for devtools and guards |

The plugin and the CLI should come from the same release. Unless you deliberately need a mixed version, install both from the same tag.

---

## For AI agents — read this first

You are installing GDA into a Godot or Unity project on this machine. The one-click installer (Option A) supports both backends; Option B and Option C cover manual placement of the CLI and plugins.

### Step 1 — Find the target project

1. If the current working directory contains `project.godot` or `ProjectSettings/ProjectVersion.txt`, use the current directory.
2. Otherwise, walk up from the current directory and use the nearest ancestor containing either marker.
3. Otherwise, use an absolute path explicitly supplied by the user.
4. Otherwise, **stop and report that neither a Godot nor a Unity project was found**. Do not guess, scan sibling directories, install globally, or create a new project.

Resolve the path and confirm the marker is a regular file, not a directory.

### Step 2 — Find the editor

For a Godot project, run `godot --version` or `godot4 --version`. If neither is on `PATH`, run the editor executable by its full path with `--version`. For a Unity project, locate its installed Unity Editor executable. Do not install the editor yourself.

### Step 3 — Confirm project-local placement

Explain that the CLI, plugin and skill books go inside this project, and that the installer adds a GDA-managed block to the project `.gitignore`. Use `--no-skills` only when the user explicitly asks to skip skill books. Do not switch to another project or another install scope without a new instruction.

### Step 4 — Install

For skill books, run the local script from the matching source tree as shown in [B3](#b3--install-skill-books). Otherwise use [Option A](#option-a--one-click-script-recommended), which installs the CLI, the backend bridge for the detected project, and skill books in one step.

- macOS/Linux: `scripts/install.sh`
- Windows: `scripts/install.ps1`

Pass the project path explicitly even if the script could auto-detect it. This makes the result deterministic.

If the one-click script fails because of network or checksum, fall back to **Option B — Manual install from GitHub Releases**. Releases before 0.3.3 are not supported for plugin install; upgrade or use **Option C**. If the user asked to build from source or needs a custom build, use **Option C**.

### Step 5 — Verify before reporting

Run the verification commands in [Verify the installation](#verify-the-installation). Do not report success based only on an installer exit code.

### Rules

- Never use `sudo`, an elevated PowerShell, or administrator rights.
- Never expose the GDA IPC endpoint beyond loopback; never proxy or forward it. There is no HTTP port service.
- Verify the installation with read-only discovery and catalog-driven queries. Do not pass `--confirm` during installation.
- Do not hand-write HTTP requests; use the CLI commands over the local IPC endpoint instead.
- Do not use `--headless` for installation verification. The plugin disables the UI and IPC registration when the editor has no drawable window.
- Modify only the project `.gitignore`, the backend bridge directory (`addons/game-develop-autopilot` for Godot, `Assets/GdaUnityBridge` for Unity), the project `.gda/` directory, and the project `.agents/skills` directories. Do not rewrite other project files, user-level GDA configuration, or other projects.
- Leave the `.gitignore` change in the working tree; whether to commit it is the user's decision. Never commit GDA-managed files themselves.
- If a step fails, report the command, exit code, and the relevant output. Do not silently skip a failed check.
- If the user asked for a specific release, pin `--version <version>`; otherwise use the latest release.

### Final report

Include:

- Which install path was used (one-click, manual release, or source build).
- Installed CLI version and path under `<project>/.gda/bin/`.
- Project path and plugin path.
- Installed skill directory, or “skipped”.
- The GDA-managed `.gitignore` block and the fact that committing it is the user's decision.
- The selected `--backend` and `--instance`, the catalog `cli_version` from `gda discover --format json`, and the result of a read-only catalog action.
- Where the four log classes live under `<project>/.gda/logs/`.
- Every command that failed, with its exit code.
- Any remaining risk (for example, the release predates 0.3.3 and cannot install the plugin).

---

## Option A — One-click script (recommended)

### macOS / Linux

Run from the Godot or Unity project root (the backend is detected from project markers, or selected with `--backend` / `-Backend`):

```bash
curl -fsSL https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/0.4.3/scripts/install.sh \
  | bash -s -- --version 0.4.3 --project "$PWD"
```

For optional skill books, use the local script in [B3](#b3--install-skill-books).

### Windows PowerShell

```powershell
& ([scriptblock]::Create((irm https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/0.4.3/scripts/install.ps1))) `
  -Version 0.4.3 -Project (Get-Location).Path
```

For optional skill books, run the local PowerShell script in [B3](#b3--install-skill-books).

If you prefer to review the script before running it:

```powershell
$script = Join-Path $env:TEMP "gda-install.ps1"
irm https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/0.4.3/scripts/install.ps1 -OutFile $script
notepad $script
& $script -Version 0.4.3 -Project (Get-Location).Path
```

### What the script does

1. Resolves the latest GitHub Release, or uses `--version` when supplied.
2. Downloads the `gda` binary for the current OS and CPU.
3. Verifies it against the release's `sha256sums.txt`.
4. Installs the CLI to `<project>/.gda/bin` with cache and installation metadata under `<project>/.gda/`. It never edits `PATH`.
5. Detects the project backend from `--project`, `GDA_PROJECT`, the current directory, or the nearest ancestor with `project.godot` or `ProjectSettings/ProjectVersion.txt`. If none is found or markers are ambiguous without `--backend`, it fails without writing files.
6. Installs the verified plugin into `<project>/addons/game-develop-autopilot` (Godot) or `<project>/Assets/GdaUnityBridge` (Unity) unless `--no-plugin` is set; an existing bridge is backed up before replacement.
7. Installs project-local skill books into `<project>/.agents/skills` unless `--no-skills` is supplied.
8. Adds a managed block to the project `.gitignore` for GDA-managed paths. It does not ignore unrelated user files, and GDA does not commit that change.

### Flags

| Flag | Meaning |
|---|---|
| `--version <version>` | Install a specific release; accepts `0.4.3` or `v0.4.3` |
| `--project <dir>` | Godot or Unity project root; must contain `project.godot` or `ProjectSettings/ProjectVersion.txt` |
| `--backend <name>` | Force `godot` or `unity` when both project markers are present |
| `--archive <path>` | Use a local release asset or a directory containing it |
| `--skills` | Install skill books into `<project>/.agents/skills` (same project-local placement; kept as a script flag) |
| `--skills-project` | Install skill books into `<project>/.agents/skills` |
| `--no-skills` | Skip skill books |
| `--no-plugin` | Install the CLI only; skip the plugin even if a project is found |
| `--skip-checksum` | Deprecated compatibility flag with no effect; checksum verification is mandatory, and a missing or unlisted asset or mismatch always fails |
| `--dry-run` | Print the planned actions without installing |

PowerShell uses the same names with `-Version`, `-Archive`, `-Project`, `-Backend`, `-Skills`, `-SkillsProject`, `-NoSkills`, `-NoPlugin`, `-SkipChecksum`, and `-DryRun`.

There is no `--scope global`, no global CLI, no global skill directory and no machine-wide installation. A second project gets its own `.gda/bin/gda[.exe]`, plugin and skills. Use `gda discover --instances` to inspect loopback registrations and pin one target with `--backend` and `--instance`; CLI-side logs stay in the project that owns the CLI, while plugin-side logs are written in the target project.

### Version compatibility

- The plugin path requires **0.3.3 or newer**. That release includes `addons.zip` in `sha256sums.txt` and writes a standard ZIP that Windows `Expand-Archive`, bsdtar, and `unzip` can open.
- On 0.3.2 and older, `sha256sums.txt` only covers the CLI binaries and the `addons.zip` archive was produced by the old packager. Those releases are not supported for plugin install; upgrade to 0.3.3+ or build from source.
- The script tries both `v<version>` and `<version>` tag forms, so releases tagged either way work.

---

## Option B — Manual install from GitHub Releases

Use this path when the one-click script is unavailable, when you need a specific version, or when the CLI cannot download the plugin archive. All destinations are inside the target Godot project.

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

Extract and install into the project:

```bash
# macOS / Linux
tar -xzf gda-<version>-<platform>.tar.gz
chmod +x gda
mkdir -p "<project>/.gda/bin"
mv gda "<project>/.gda/bin/gda"
"<project>/.gda/bin/gda" --version
```

```powershell
# Windows PowerShell
Expand-Archive -Path gda-<version>-windows-x64.zip -DestinationPath $env:TEMP\gda-cli -Force
New-Item -ItemType Directory -Force -Path "<project>\.gda\bin" | Out-Null
Move-Item -Force "$env:TEMP\gda-cli\gda.exe" "<project>\.gda\bin\gda.exe"
& "<project>\.gda\bin\gda.exe" --version
```

No `PATH` edit is needed; use the resolved project-local path for every command.

macOS: clear the quarantine attribute only after the checksum matches:

```bash
xattr -d com.apple.quarantine "<project>/.gda/bin/gda"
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

### B2a — Create the project installation marker

The CLI and the editor plugin both require a valid project marker. Create it after B1 and B2, replacing `<version>` with the installed release:

```bash
mkdir -p "<project>/.gda"
cat > "<project>/.gda/install.json" <<'JSON'
{"schema_version":1,"scope":"project","version":"<version>","components":["cli","plugin"]}
JSON
```

```powershell
New-Item -ItemType Directory -Force -Path "<project>\.gda" | Out-Null
@'
{"schema_version":1,"scope":"project","version":"<version>","components":["cli","plugin"]}
'@ | Set-Content -NoNewline -Encoding utf8 "<project>\.gda\install.json"
```

A missing, malformed, or non-project marker makes the CLI and the plugin fail with an explicit reinstall hint. Neither falls back to a user-wide installation.

macOS may quarantine the downloaded ZIP or library. If Godot cannot load the plugin, clear it after verifying:

```bash
xattr -dr com.apple.quarantine "<project>/addons/game-develop-autopilot"
```

### B3 — Install skill books

Download and extract the [0.4.3 source archive](https://github.com/jesspig/Game-Develop-Autopilot/archive/refs/tags/0.4.3.zip). Run one command from the extracted directory containing both `scripts/` and `skills/`. The release CLI archive contains only the executable. The local script installs the CLI and plugin as well as the selected project-local skill books.

```bash
# Project-local skills (the only supported placement)
bash scripts/install.sh --version 0.4.3 --project "<project>" --skills-project
```

On Windows use `scripts/install.ps1 -Version 0.4.3 -Project "<project>" -SkillsProject`. The current `gda` command surface has no separate skill-install command; discover actions with `gda discover --format json`. There is no global skill directory.

### B4 — Add the GDA-managed `.gitignore` block

If you installed manually, add a managed block to the project root `.gitignore` so GDA files stay untracked. Keep existing entries untouched and do not ignore unrelated user files:

```gitignore
# >>> GDA managed (project install) >>>
/.gda/
/addons/game-develop-autopilot/
/addons/.gda-install-*/
/addons/.game-develop-autopilot.old-*/
/.agents/skills/gda-bootstrap/
/.agents/skills/gda-command-composition/
/.agents/skills/gda-project-authoring/
/.agents/skills/gda-project-restructure/
/.agents/skills/gda-runtime-verification/
/.agents/skills/gda-safe-operations/
# <<< GDA managed (project install) <<<
```

The block ignores `.gda/` (including all four log classes), the plugin, installer temporary/backup paths and the installed skill directories. GDA does not commit its own files; whether to commit the `.gitignore` change is the user's decision.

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
git clone --branch 0.4.3 --recurse-submodules https://github.com/jesspig/Game-Develop-Autopilot.git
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

Verify the same files listed in B2, then add the `.gitignore` block from B4 and install the project-local CLI below.

### C3 — Install the CLI from the local build

The CLI is a single C++ binary. Build the `gda_cli` target and copy it into the project:

```bash
cmake --preset release -DGDA_ENABLE_TESTS=OFF
cmake --build --preset release --target gda_cli
mkdir -p "<project>/.gda/bin"
cp build/release/gda "<project>/.gda/bin/gda"
chmod +x "<project>/.gda/bin/gda"
"<project>/.gda/bin/gda" --version
```

On Windows the binary is `build\release\gda.exe`; copy it to `<project>\.gda\bin\gda.exe` and run `gda.exe --version` from that path. Never copy it to a user bin directory or add it to `PATH`.

Create the same marker described in [B2a](#b2a--create-the-project-installation-marker) after copying the binary; a source-built CLI is rejected without it.

To upgrade, follow the [upgrade procedure](#upgrade) and keep the CLI and plugin on the same release.

### C4 — Verify the source build

```bash
bun run gda-dev-tools build --debug --all && ctest --preset debug
```

The behavioral tests assert command contracts and editor state directly. To run only the guards, use `ctest --preset debug -L guard`.

A source build contains only the host platform library. Use the release pipeline when you need Windows, Linux, and macOS libraries in one package.

---

## Unity backend setup

The Unity backend is a self-contained C# implementation of the same protocol; it does not reuse the Godot GDExtension control plane. No external SDK or translation layer is required.

1. Run the [Option A](#option-a--one-click-script-recommended) one-click installer from the Unity project root (or pass `--backend unity` / `-Backend unity`). It installs the CLI, writes `<project>/.gda/install.json`, and extracts `unity/GdaUnityBridge/Protocol/` and `unity/GdaUnityBridge/Editor/` from the verified `addons.zip` into `<project>/Assets/GdaUnityBridge`. The `InitializeOnLoad` bootstrap starts on Editor load and publishes a loopback registration with `backend` set to `unity` under `<project>/.gda/instances/`. It refuses `GDA_PORT` and `GDA_HOST`, keeps its token in memory, and clears stale registrations for that project.
2. For a manual path without the one-click script, place `unity/GdaUnityBridge/Protocol/` and `unity/GdaUnityBridge/Editor/` into `<project>/Assets/GdaUnityBridge/`, prepare `<project>/.gda/install.json` with `{"schema_version":1,"scope":"project"}`, and install the `gda` CLI into `<project>/.gda/bin/` using [Option B](#option-b--manual-install-from-github-releases) or [Option C](#option-c--build-from-source-and-install).
3. Verify through [Connect through the CLI](#connect-through-the-cli): `gda discover --instances` must show a live `unity` backend, and `gda discover --format json` returns that backend's self-reported `action × dimension × input_schema` catalog. Action names and target syntax are backend-specific; do not reuse Godot catalog assumptions.
4. Cross-language protocol conformance assertions live in `unity/GdaUnityBridge.Tests/` and run with `dotnet` or inside Unity Editor; see [Tests](docs/wiki/tests.md).

---

## Connect through the CLI

The executable is `<project>/.gda/bin/gda.exe` on Windows and `<project>/.gda/bin/gda` on macOS/Linux. The examples below write `gda` for that resolved executable path; project commands do not require a `PATH` entry. Use the full local path, quote it when it contains spaces, and do not substitute another same-named command.

1. Open your project in its editor session (graphical Godot editor, or Unity Editor with the C# bridge loaded). The CLI does not start or stop editors.
2. Explore the CLI locally.

   ```bash
   gda --help
   gda discover --instances
   gda discover --format json
   gda <action> --help
   ```

   Follow the three-stage flow: select a loopback instance with `gda discover --instances` and pin it with `--backend NAME --instance ID`, discover the current action catalog with `gda discover --format json` (or `gda commands --format json`) including `cli_version` and `capabilities.get` self-reported `action × dimension × input_schema`, then inspect `dimensions`, `input_schema` and `confirmation` with `gda <action> --help`. These local checks can succeed even if the editor is unreachable. The resolved path must be the target project executable.
3. Open a scene and verify a read-only result with a catalog-validated call.

   ```bash
   gda <action> --backend NAME --instance ID --<dimension> TARGET --args JSON
   ```

   `<action>` and `<dimension>` must come from this round's catalog; match `--args` to `input_schema`. If multiple instances are registered, select one explicitly with `--instance`. The plugin publishes loopback registration records under `<project>/.gda/instances/` for project installations.

For a second project, use that project's own CLI and its own loopback registrations; CLI-side logs stay in the CLI-owning project and plugin-side logs stay in the target project.

The IPC endpoint is chosen and published by the plugin, not by the CLI. Never hardcode an endpoint from documentation or from another project; re-read the connection record after every editor restart.

For Godot, do not use `--headless` for this check; the plugin disables the UI and IPC instance registration when the editor has no drawable window. For Unity, a non-quitting Editor session (including `-batchmode -nographics`) keeps the loopback registration alive; quitting the Editor removes it.

---

## Verify the installation

Run these in order, using the resolved CLI path from the project:

```bash
gda --version
gda discover --instances
gda discover --format json
gda <action> --help
```

Expected:

- `gda --version` prints the installed version.
- `gda discover --instances` lists loopback registrations (`127.0.0.1` or `::1`), and `--prune-stale` removes stale records only when requested explicitly.
- `gda discover --format json` (or `gda commands --format json`) returns the current catalog root object with `cli_version` and `capabilities.get` self-reported `action × dimension × input_schema`.
- `gda <action> --help` shows `description`, `dimensions`, `input_schema` and `confirmation` for one catalog action.
- A catalog-validated read returns a unified JSON envelope (`0`/`1`/`2`/`3`/`4`/`130` exit states, catalog errors `21`..`24`).
- The project `.gitignore` contains the GDA managed block, and no GDA-managed path is tracked.

If the read-only scene check cannot connect, open the project and a scene in the graphical editor and retry. If it still fails, check that the plugin directory exists and that the editor loaded the plugin.

---

## Project logs

All logs live under `<project>/.gda/logs/` and are ignored by the `.gitignore` managed block. They are written independently on each side:

- `operations/sessions/<plugin-session-id>/` with `meta.json`, `events.jsonl` and `operations/latest.json`: plugin-side operation log (requests, validation, start, steps, results, failures, cancellation, timeout, timing, `request_id`/`task_id`/`trace`, plus plugin-visible connection errors and plugin system/control-plane diagnostics).
- `cli/operations/runs/<cli-run-id>/` with `meta.json`, `events.jsonl` and `cli/latest.json`: CLI-side operation log (command intent, target resolution, connect/auth, send/wait, response/failure/timeout, exit code). Compare `request_id` with the plugin side; CLI timeout with plugin completion is normal.
- `editor-output/segments/<segment-id>/` with `meta.json`, `output.log` and `editor-output/latest.json`: raw editor output panel text, segmented by game start or panel clear. Clearing starts a new segment without deleting old ones; panel text may include forwarded game output.
- `debugger/runs/<run-id>/` with `meta.json`, `events.jsonl` and `debugger/latest.json`: debugger/game run log, only while a game runs, segmented per run; stdout/stderr, `debugger.error`, `game.ready` and lifecycle events. `debugger/sessions/<editor-session>.json` links editor sessions to game runs.

Read the latest pointer or a segment directly, for example:

```bash
cat .gda/logs/operations/latest.json
cat .gda/logs/cli/latest.json
tail -n 50 .gda/logs/operations/sessions/<plugin-session-id>/events.jsonl
tail -n 80 .gda/logs/editor-output/segments/<segment-id>/output.log
tail -n 80 .gda/logs/debugger/runs/<run-id>/events.jsonl
```

See [项目级分段日志](docs/wiki/observability.md) for the full layout, fields and filtering examples.

---

## Upgrade

To upgrade to 0.4.3, close the editor and run this command from the project root. For another release, use its tag and matching version.

```bash
curl -fsSL https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/0.4.3/scripts/install.sh \
  | bash -s -- --version 0.4.3 --project "$PWD"
```

Project installs update only this project:

- Replaces `<project>/.gda/bin/gda[.exe]`, `<project>/.gda/cache/`, metadata and project-local skill books; it does not update another project or any global location.
- Replaces `<project>/addons/game-develop-autopilot` (Godot) or `<project>/Assets/GdaUnityBridge` (Unity); the existing installer keeps the previous release in a hidden backup alongside the bridge.
- Back up edited skill files before updating. Reinstall from the matching release so skills and CLI stay aligned.
- Keeps historical logs under `<project>/.gda/logs/`; check the new `latest.json` pointers after the upgrade.
- Keep the `.gitignore` managed block; do not commit GDA-managed files.
- Restart the editor and re-read the connection record in `<project>/.gda/instances/`.

---

## Uninstall

1. Stop the editor for the project.
2. Save any logs you need from `<project>/.gda/logs/` first; uninstall deletes them with `.gda/`.
3. Remove the backend bridge:
   ```text
   <project>/addons/game-develop-autopilot   (Godot)
   <project>/Assets/GdaUnityBridge           (Unity)
   ```
4. Remove the project-local CLI, cache, instances, metadata and all logs:
   ```text
   <project>/.gda/
   ```
5. Remove the installed GDA skill directories:
   ```text
   <project>/.agents/skills/gda-*
   ```
6. Remove the GDA managed block from the project `.gitignore`. Decide separately whether to commit that `.gitignore` change; do not commit GDA-managed files.
7. Remove any scripts or notes that hardcode a legacy port or IPC endpoint. No `PATH` entry was added by GDA.

To uninstall from more than one project, repeat these steps in each project. There is no global CLI, global skill directory or user-level GDA install to remove.

---

## Troubleshooting

| Symptom | Check | Fix |
|---|---|---|
| `gda: command not found` | Resolved executable path | Use `<project>/.gda/bin/gda` (`.exe` on Windows); no `PATH` change is needed. Do not substitute another installed CLI. |
| Project CLI reports an invalid installation marker | `<project>/.gda/install.json` and `.gda/bin/gda[.exe]` | Reinstall the matching release into this project. Do not fall back to a global CLI or write data to the user directory. |
| CLI cannot find a project-local instance | Target project and graphical editor state | Run `gda discover --instances` with the target project's CLI, pin a live loopback record with `--backend` and `--instance`, and prune stale records explicitly with `--prune-stale`. Open the project in a graphical editor; no fallback to another project's storage exists. |
| Download fails with 404 | Release tag and asset name | Use the one-click script or `releases/latest`; the script tries both `v<version>` and `<version>` tags. |
| `checksum mismatch` | Downloaded archive and `sha256sums.txt` | Delete the cached archive and retry. Do not bypass the mismatch. |
| `addons.zip is not listed in sha256sums.txt` | Release version | Releases 0.3.2 and older are not supported for plugin install; upgrade to 0.3.3+ or build from source. |
| `no running Game Develop Autopilot instance` | Editor is open and graphical | Open the project in a graphical editor; the CLI has no command to start an editor. |
| Plugin missing | `addons/game-develop-autopilot/game-develop-autopilot.gdextension` | Re-run the one-click script with `--project "<project>"`, or extract `addons.zip` manually (B2). |
| GDExtension load error | Godot output panel and the library file name | Confirm the library matches the OS/CPU, clear the macOS quarantine attribute, and re-extract `addons.zip`. |
| `godot: command not found` | `godot --version` | Install a Godot 4.7+ editor or put it on `PATH`; the CLI does not locate or launch the editor executable. |
| macOS refuses to run `gda` | Quarantine attribute | Verify the checksum first, then `xattr -d com.apple.quarantine "<project>/.gda/bin/gda"`. |
| Windows SmartScreen warning | Zone identifier on the ZIP | Unblock the ZIP before extracting. |
| Stale endpoint or legacy port field | Per-instance registration file | Re-read the IPC connection record; do not hardcode a port. |
| Skill books are unavailable | Local `skills/gda-bootstrap/SKILL.md` | Run the installer from the extracted source archive as described in [B3](#b3--install-skill-books). |
| Headless editor has no IPC endpoint | Editor has no drawable window | Use a graphical editor session; `GDA_FORCE_HEADLESS` and headless mode disable the plugin UI and IPC registration. |
| Logs missing after a panel clear | `editor-output/segments/` and other log roots | Clearing starts a new editor-output segment; older segments stay in `.gda/logs/`. Check the relevant `latest.json` pointer. |

---

## Security

- The CLI reaches a loopback-only IPC instance. Never expose, proxy, or forward the endpoint; no HTTP port service exists.
- Only actions whose catalog `confirmation` rule allows it can run without `--confirm`. Review the action, dimension, target and `--args` against `input_schema` before adding `--confirm`; `CONFIRMATION_REQUIRED` with `request_sent=false` means nothing was sent.
- Keep installation checks read-only. Review each step of a [composition program](docs/wiki/modules/cli.md) before confirming; default redaction applies, and read back the same target after a write.
- Verify downloaded archives against `sha256sums.txt` before installing.
- Prefer the official GitHub Releases. If you use a mirror, set `GDA_GITHUB_BASE` only to a source you trust.
- All GDA files are installed inside the Godot project; do not run the installers as root or administrator and never elevate to install.
- The plugin does not install Godot or modify project files other than `addons/game-develop-autopilot`, `.gda/`, project skills and the managed `.gitignore` block. Whether to commit the `.gitignore` change is the user's decision.
- Logs may contain project content and raw panel text. Save and share them deliberately; structured sensitive values are redacted by default, but raw output text is not guaranteed to be redacted.