# Install Game Develop Autopilot

> **For AI agents:** read the raw file, not the rendered GitHub page:
> `https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/master/INSTALL.md`.
> Follow the agent flow below before running any command.

Game Develop Autopilot (GDA) has two installable parts:

- **Editor plugin** — a GDExtension that runs inside the Godot editor and makes the project reachable from the CLI. It is installed per Godot project.
- **`gda` CLI** — discovers the plugin's local instance and runs operations as composed commands that print a JSON envelope. It is installed once per machine.
- **Skill books** — optional Agent Skills that teach an AI client the GDA calling protocol. They can be installed globally or per project.

GDA does **not** install Godot itself. A Godot 4.7+ editor must already be available.

---

## 中文速览

- 推荐路径：在 Godot 工程根目录执行一键脚本。脚本会安装 `gda` CLI、识别 `project.godot` 并安装插件；技能书按你的选择装到全局或项目内。
- 全局技能目录：`~/.agents/skills`（Windows：`%USERPROFILE%\.agents\skills`）。
- 项目级技能目录：`<project>/.agents/skills`。
- Agent 在安装前必须问你：技能书装全局、装项目内，还是跳过。
- 一键脚本未识别到 Godot 工程时只安装 CLI，不安装插件；此时传入 `--project <工程目录>`。
- 安装后用 `gda commands` 读取现场命令面、用 `gda driver status` 确认当前后端；无需配置客户端或 HTTP 端口。
- 退出码是六态：`0` 成功、`1` 工具失败、`2` 传输/环境失败、`3` 用法错误、`4` 需要确认（未确认则失败）、`130` 中断；见 `gda --help`。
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
| Build from source | Git, CMake 3.28+, C++17 compiler, optional Ninja; Bun 1.4+ only for devtools, guards, and golden comparison |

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

Run `godot --version` or `godot4 --version`. If neither is on `PATH`, ask the user for the editor executable and pass it later with `--godot`. Do not install Godot yourself.

### Step 3 — Ask about skill books

Ask the user exactly one scope question before installing:

> Install the GDA skill books globally for this user (`~/.agents/skills`, shared by all Godot projects), only inside this project (`<project>/.agents/skills`), or skip them?

Do not choose silently. If the session is non-interactive and the user did not specify a scope, skip the skill books and say so in the final report.

- Global: pass `--skills` to the one-click script.
- Project: pass `--skills-project` to the one-click script.
- Skip: pass neither flag.

### Step 4 — Install

Use the one-click script by default:

- macOS/Linux: `scripts/install.sh`
- Windows: `scripts/install.ps1`

Pass the project path explicitly even if the script could auto-detect it. This makes the result deterministic.

If the one-click script fails because of network or checksum, fall back to **Option B — Manual install from GitHub Releases**. Releases before 0.3.3 are not supported for plugin install; upgrade or use **Option C**. If the user asked to build from source or needs a custom build, use **Option C**.

### Step 5 — Verify before reporting

Run the verification commands in [Verify the installation](#verify-the-installation). Do not report success based only on an installer exit code.

### Rules

- Never use `sudo`, an elevated PowerShell, or administrator rights.
- Never expose the GDA IPC endpoint beyond loopback; never proxy or forward it. There is no HTTP port service.
- Do not pass `--confirm` to high-risk tools during installation (`destructive`, `process`, `code_execute`, `game_runtime`).
- Do not hand-write HTTP requests; use the CLI commands over the local IPC endpoint instead.
- Do not use `--headless` for installation verification. The plugin disables the UI and IPC registration when the editor has no drawable window.
- Modify only `addons/game-develop-autopilot` and the selected skill directory. Do not rewrite project files.
- If a step fails, report the command, exit code, and the relevant output. Do not silently skip a failed check.
- If the user asked for a specific release, pin `--version <version>`; otherwise use the latest release.

### Final report

Include:

- Which install path was used (one-click, manual release, or source build).
- Installed CLI version and path.
- Project path and plugin path.
- Skill scope and skill directory, or “skipped”.
- The selected backend from `gda driver status` and the result of a read command such as `gda get --scene Level/Player --property position`.
- Every command that failed, with its exit code.
- Any remaining risk (for example, the release predates 0.3.3 and cannot install the plugin).

---

## Option A — One-click script (recommended)

### macOS / Linux

Run from the Godot project root:

```bash
curl -fsSL https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/v0.4.0/scripts/install.sh \
  | bash -s -- --project "$PWD" --skills
```

Use `--skills-project` instead of `--skills` for project-only skill books.

### Windows PowerShell

```powershell
& ([scriptblock]::Create((irm https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/v0.4.0/scripts/install.ps1))) `
  -Project (Get-Location).Path -Skills
```

Use `-SkillsProject` instead of `-Skills` for project-only skill books.

If you prefer to review the script before running it:

```powershell
$script = Join-Path $env:TEMP "gda-install.ps1"
irm https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/v0.4.0/scripts/install.ps1 -OutFile $script
notepad $script
& $script -Project (Get-Location).Path -Skills
```

### What the script does

1. Resolves the latest GitHub Release, or uses `--version` when supplied.
2. Downloads the `gda` binary for the current OS and CPU.
3. Verifies it against the release's `sha256sums.txt`.
4. Installs it to `~/.game-develop-autopilot/bin` and adds that directory to the user `PATH` unless `--no-path` is set.
5. Detects a Godot project from `--project`, `GDA_PROJECT`, the current directory, or the nearest parent directory.
6. Installs the plugin into `<project>/addons/game-develop-autopilot` when a project was found and `--no-plugin` was not set.
7. Installs skill books globally or per project when requested.

The plugin step is project-scoped. If no project is found, the script installs only the CLI and prints an instruction to re-run with `--project`.

### Flags

| Flag | Meaning |
|---|---|
| `--version <version>` | Install a specific release; accepts `0.3.3` or `v0.3.3` |
| `--prefix <dir>` | CLI install directory; default `~/.game-develop-autopilot/bin` |
| `--archive <path>` | Use a local release asset or a directory containing it |
| `--project <dir>` | Godot project directory; must contain `project.godot` |
| `--skills` | Install skill books globally to `~/.agents/skills` |
| `--skills-project` | Install skill books only into `<project>/.agents/skills` |
| `--no-plugin` | Install the CLI only; skip the plugin even if a project is found |
| `--no-path` | Do not modify the user `PATH` |
| `--skip-checksum` | Allow a listed asset to be absent from `sha256sums.txt`; a missing or undownloadable checksum manifest still fails, and mismatches still fail |
| `--dry-run` | Print the planned actions without installing |

PowerShell uses the same names with `-Version`, `-Prefix`, `-Archive`, `-Project`, `-Skills`, `-SkillsProject`, `-NoPlugin`, `-NoPath`, `-SkipChecksum`, and `-DryRun`.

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

Skill books are installed by the one-click script (Option A). Choose one scope by passing a flag when you run it:

```bash
# Global, shared by all projects / 全局（所有项目共享）
bash scripts/install.sh --project "<project>" --skills

# Project-only / 仅当前项目
bash scripts/install.sh --project "<project>" --skills-project
```

On Windows use `scripts/install.ps1 -Project "<project>" -Skills` or `-SkillsProject`. The current `gda` command surface has no separate skill-install command; do not look for one in `gda commands`.

Do not install both scopes unless the user explicitly wants both; some clients may discover duplicate skills.

---

## Option C — Build from source and install

Use this path for contributing, custom builds, or when release binaries are unavailable.

### C1 — Prerequisites

- Git with submodule support
- CMake 3.28+
- A C++17 compiler (Visual Studio 2022, clang, or GCC)
- Bun 1.4+ (devtools, guards, and golden comparison only; the CLI binary itself needs no Bun at runtime)
- Optional: Ninja. Without Ninja, the devtools automatically use the `*-portable` CMake presets.
- Godot 4.7+ for verification

### C2 — Clone and build

```bash
git clone --recurse-submodules https://github.com/jesspig/Game-Develop-Autopilot.git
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

### C3 — Install the CLI from the checkout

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

Self-update uses the same binary: `gda update cli` hands off to `--apply-update`, which replaces the running executable after the parent exits and verifies the new `--version`.

### C4 — Verify the source build

```bash
ctest --preset debug -R "cli_unit|cli_contract"
bun tests/cli/golden_compare.ts --exe build/debug/gda.exe
```

The golden comparison must report 19/19 (the fixture count in `tests/data/cli_golden/manifest.json`); the guard label (`ctest --preset debug -L guard`) covers the command contract and skill books.

A source build contains only the host platform library. Use the release pipeline when you need Windows, Linux, and macOS libraries in one package.

---

## Connect through the CLI

1. Open your project in a **graphical** Godot editor session. The CLI does not start or stop editors.
2. Read the live command surface and confirm the selected backend:
   ```bash
   gda commands --format json
   gda driver status
   ```
   `gda commands --format json` is the authoritative list of verbs, dimensions and flags; `gda driver status` reports the active backend. The endpoint and authentication metadata live in the per-instance registration file under `<gda_home>/projects/<project>/instances/*.json` (`endpoints.ipc`). Any `port` field is legacy registration metadata; no HTTP service listens on it. There is no URL to copy into a client: every operation is a `gda` command that prints a JSON envelope.
3. Compose a call from that surface, for example a read:
   ```bash
   gda get --scene Level/Player --property position
   ```
   Adjust the scene path to your project. High-risk verbs (`set` / `call` / `signal` / `exec` / `txn`) return a confirmation summary; re-run the same command with `--confirm` after reviewing it.
4. Confirm with `gda driver status` that the backend is selected, and with the read command that the project is reachable.

The IPC endpoint is chosen and published by the plugin, not by the CLI. Never hardcode an endpoint from documentation or from another project; re-read the connection record after every editor restart.

Do not use `--headless` for this check. The plugin disables the UI and IPC instance registration when the editor has no drawable window.

---

## Verify the installation

Run these in order:

```bash
gda --version
gda commands --format json
gda driver status
gda list --class Node2D --what methods
gda get --scene Level/Player --property position
```

Expected:

- `gda --version` prints the installed version.
- `gda commands --format json` reports `surface=composed` and the verb and dimension list.
- `gda driver status` reports the selected backend; the loopback IPC endpoint details (`endpoints.ipc`) are in the per-instance registration file.
- `gda list --class Node2D --what methods` returns reflected members from the live instance.
- `gda get --scene Level/Player --property position` returns a successful JSON envelope for a scene in your project.

If a composed verb fails, open the graphical editor first and retry. If it still fails, check that the plugin directory exists and that the editor loaded the plugin.

---

## Upgrade

The installer is idempotent. Re-run the same one-click command to replace the CLI and plugin:

```bash
curl -fsSL https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/v0.4.0/scripts/install.sh \
  | bash -s -- --project "$PWD" --skills
```

- The CLI binary is replaced in `~/.game-develop-autopilot/bin`.
- The installer replaces `<project>/addons/game-develop-autopilot` and keeps the previous version in a hidden `addons/.game-develop-autopilot.old-*` directory so Godot skips it during import. If an older installer left visible `addons/game-develop-autopilot.old-*` backups, move them outside the project before reopening it.
- Skill books are overwritten because the script passes `--force`; the installed set contains 25 Markdown files (7 `SKILL.md` files plus 18 `.md` files under `references` or `assets`).
- Re-read the connection record after the upgrade. The IPC endpoint is authoritative only after the editor restarts.

For manual upgrades, replace the CLI binary and repeat the B2 manual plugin step.

---

## Uninstall

1. Stop the editor for the project.
2. Remove the plugin:
   ```text
   <project>/addons/game-develop-autopilot
   ```
3. Remove the CLI and its cache:
   ```text
   ~/.game-develop-autopilot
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
| `gda: command not found` | `gda --version` | Use the full path `~/.game-develop-autopilot/bin/gda`, or add that directory to `PATH` and open a new shell. |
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
| Skills install fails because files exist | Existing skill books | Choose the other scope flag, or remove the stale `gda-*` directories before re-running the script. |
| Headless editor has no IPC endpoint | Editor has no drawable window | Use a graphical editor session; `GDA_FORCE_HEADLESS` and headless mode disable the plugin UI and IPC registration. |

---

## Security

- The CLI reaches a loopback-only IPC instance. Never expose, proxy, or forward the endpoint; no HTTP port service exists.
- High-risk tools (`destructive`, `process`, `code_execute`, `game_runtime`) require `confirm=true`; there is no global allow list.
- Do not pass `--confirm` during installation. Review the tool description and target before confirming a high-risk call.
- Verify downloaded archives against `sha256sums.txt` before installing.
- Prefer the official GitHub Releases. If you use a mirror, set `GDA_GITHUB_BASE` only to a source you trust.
- The CLI and plugin are installed in user directories; do not run the installers as root or administrator.
- The plugin does not install Godot or modify project files other than `addons/game-develop-autopilot`.
