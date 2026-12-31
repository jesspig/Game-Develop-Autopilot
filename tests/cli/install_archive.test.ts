import { describe, expect, test } from "bun:test";
import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { writeZip } from "../../devtools/lib/zip";

const root = path.resolve(import.meta.dir, "../..");
const addon = "game-develop-autopilot";
const version = fs.readFileSync(path.join(root, "VERSION"), "utf8").trim();
const bash = process.env.GDA_TEST_BASH ?? (process.platform === "win32"
  ? ["Git/bin/bash.exe", "Git/usr/bin/bash.exe"]
      .map(rel => path.join(process.env.ProgramFiles ?? "", rel))
      .find(candidate => fs.existsSync(candidate)) ?? "bash"
  : "bash");
const shells = process.platform === "win32" ? ["bash", "pwsh"] : ["bash"];
const begin = "# >>> GDA managed (project install) >>>";
const end = "# <<< GDA managed (project install) <<<";
const gdaSkills = [
  "gda-bootstrap",
  "gda-command-composition",
  "gda-project-authoring",
  "gda-project-restructure",
  "gda-runtime-verification",
  "gda-safe-operations",
];

function fixture(shell: string, backend: "godot" | "unity" = "godot") {
  const parent = path.join(root, ".handoff/evidence/install");
  fs.mkdirSync(parent, { recursive: true });
  const dir = fs.mkdtempSync(path.join(parent, "local-"));
  const project = path.join(dir, "new project");
  const target = backend === "unity"
    ? path.join(project, "Assets", "GdaUnityBridge")
    : path.join(project, "addons", addon);
  fs.mkdirSync(project);
  if (backend === "unity") {
    fs.mkdirSync(path.join(project, "ProjectSettings"));
    fs.writeFileSync(path.join(project, "ProjectSettings/ProjectVersion.txt"), "m_EditorVersion: 6\n");
  } else {
    fs.writeFileSync(path.join(project, "project.godot"), "config_version=5\n");
  }
  const archive = path.join(dir, "archive");
  fs.mkdirSync(archive);
  const sums: string[] = [];
  function zip(name: string, files: string[]) {
    const file = path.join(archive, name);
    writeZip(file, files.map(entry => ({ name: entry, data: Buffer.from("new"), mtime: new Date() })));
    sums.push(createHash("sha256").update(fs.readFileSync(file)).digest("hex") + "  " + name);
  }
  zip(`gda-${version}-windows-x64.zip`, ["gda.exe"]);
  zip("addons.zip", [
    `addons/${addon}/${addon}.gdextension`, `addons/${addon}/payload`,
    "unity/GdaUnityBridge/Protocol/GcpServer.cs", "unity/GdaUnityBridge/Editor/GdaUnityBootstrap.cs",
  ]);
  fs.writeFileSync(path.join(archive, "sha256sums.txt"), sums.join("\n") + "\n");
  function install(skip = false, fault = "") {
    const command = shell === "bash"
      ? [bash, path.join(root, "scripts/install.sh").replace(/\\/g, "/"), "--version", version,
         "--archive", "archive", "--project", "new project", ...(skip ? ["--no-plugin"] : [])]
      : ["pwsh", "-NoProfile", "-File", path.join(root, "scripts/install.ps1"), "-Version", version,
         "-Archive", "archive", "-Project", "new project", ...(skip ? ["-NoPlugin"] : [])];
    if (fault === "windows-tar") {
      fs.writeFileSync(path.join(dir, "windows-tar.sh"), [
        'command() {',
        '  if [[ "$1" == -v && ( "$2" == unzip || "$2" == bsdtar ) ]]; then return 1; fi',
        '  builtin command "$@"',
        '}',
        'source "$@"',
      ].join("\n"));
      command.splice(1, 0, "windows-tar.sh");
    } else if (fault) {
      if (shell === "bash") {
        fs.writeFileSync(path.join(dir, "failure.sh"), [
          'mv() {',
          '  if [[ ( "$1" == *.new-* && "$FAULT" != copy ) || ( "$1" == *.old-* && "$FAULT" = restore-fails ) ]]; then return 1; fi',
          '  command mv "$@"',
          '}',
          'cp() {',
          '  if [[ "$1" = -R && "$FAULT" = copy ]]; then',
          '    mkdir -p "$3" && touch "$3/partial"',
          '    return 1',
          '  fi',
          '  command cp "$@"',
          '}',
          'source "$@"',
        ].join("\n"));
        command.splice(1, 0, "failure.sh");
      } else {
        fs.writeFileSync(path.join(dir, "failure.ps1"), [
          'function Move-Item {',
          '  param([Alias("Path")][string]$LiteralPath, [string]$Destination, [switch]$Force, [string]$ErrorAction)',
          '  if (($LiteralPath -like "*.new-*" -and $env:FAULT -ne "copy") -or ($LiteralPath -like "*.old-*" -and $env:FAULT -eq "restore-fails")) { throw "move interrupted" }',
          '  Microsoft.PowerShell.Management\\Move-Item -LiteralPath $LiteralPath -Destination $Destination -Force:$Force',
          '}',
          'function Copy-Item {',
          '  if ($args -contains "-Recurse" -and $env:FAULT -eq "copy") {',
          '    New-Item -ItemType Directory -Force -Path $args[3] | Out-Null',
          '    New-Item -ItemType File -Path (Join-Path $args[3] "partial") | Out-Null',
          '    throw "copy interrupted"',
          '  }',
          '  Microsoft.PowerShell.Management\\Copy-Item @args',
          '}',
          '& $args[0] -Version $env:VERSION_FOR_TEST -Archive archive -Project "new project"',
        ].join("\n"));
        command.splice(3, 0, "failure.ps1");
      }
    }
    const result = Bun.spawnSync(command, { cwd: dir, env: { ...process.env, HOME: dir, USERPROFILE: dir,
      FAULT: fault, VERSION_FOR_TEST: version, GDA_TEST_UNAME_S: "MINGW64", PROCESSOR_ARCHITECTURE: "AMD64" }, timeout: 60000 });
    return { code: result.exitCode, output: result.stdout.toString() + result.stderr.toString() };
  }
  function raw(extra: string[], cwdDir = dir, extraEnv: Record<string, string> = {}) {
    const command = shell === "bash"
      ? [bash, path.join(root, "scripts/install.sh").replace(/\\/g, "/"), ...extra]
      : ["pwsh", "-NoProfile", "-File", path.join(root, "scripts/install.ps1"), ...extra];
    const result = Bun.spawnSync(command, { cwd: cwdDir, env: { ...process.env, HOME: dir, USERPROFILE: dir,
      GDA_TEST_UNAME_S: "MINGW64", PROCESSOR_ARCHITECTURE: "AMD64", ...extraEnv }, timeout: 60000 });
    return { code: result.exitCode, output: result.stdout.toString() + result.stderr.toString() };
  }
  return { dir, target, project, install, raw, backend };
}

function normalized(text: string) {
  return text.replace(/\r\n/g, "\n");
}

function expectedBlock(noSkills = false) {
  const lines = [
    begin,
    "/.gda/",
    "/addons/game-develop-autopilot/",
    "/addons/.gda-install-*/",
    "/addons/.game-develop-autopilot.old-*/",
    ...(noSkills ? [] : gdaSkills.map(name => `/.agents/skills/${name}/`)),
    end,
  ];
  return lines.join("\n");
}

for (const shell of shells) {
  for (const state of ["empty", "restore", "restore-fails"]) {
    test(shell + " binary switch failure: " + state, () => {
      const { install, project } = fixture(shell);
      const bin = path.join(project, ".gda/bin");
      const exe = path.join(bin, "gda.exe");
      fs.mkdirSync(bin, { recursive: true });
      if (state !== "empty") fs.writeFileSync(exe, "old binary");
      const failed = install(false, state);
      expect(failed.code).not.toBe(0);
      expect(failed.output).toContain("failed to install new binary");
      if (state === "restore") {
        expect(failed.output).toContain("was restored");
        expect(fs.readFileSync(exe, "utf8")).toBe("old binary");
      } else {
        expect(failed.output).not.toContain("was restored");
        expect(fs.existsSync(exe)).toBe(false);
        if (state === "restore-fails") {
          expect(failed.output).toContain("restore failed");
          const backups = fs.readdirSync(bin).filter(n => n.startsWith("gda.exe.old-"));
          expect(backups).toHaveLength(1);
          expect(fs.readFileSync(path.join(bin, backups[0]), "utf8")).toBe("old binary");
        }
      }
      expect(fs.existsSync(path.join(project, ".gitignore"))).toBe(false);
    }, 90000);
  }

  test(shell + " partial plugin copy keeps the previous plugin intact", () => {
    const { target, install, project } = fixture(shell);
    fs.mkdirSync(target, { recursive: true });
    fs.writeFileSync(path.join(target, "payload"), "original");
    const failed = install(false, "copy");
    expect(failed.code).not.toBe(0);
    expect(failed.output).toContain("failed to stage plugin");
    expect(fs.readdirSync(target)).toEqual(["payload"]);
    expect(fs.readFileSync(path.join(target, "payload"), "utf8")).toBe("original");
    expect(fs.existsSync(path.join(project, ".gitignore"))).toBe(false);
  }, 90000);

  test(shell + " installs into an empty project and upgrades without nesting", () => {
    const { dir, target, install, project } = fixture(shell);
    const result = install();
    expect(result.code, result.output).toBe(0);
    expect(fs.readFileSync(path.join(dir, "new project/.gda/bin/gda.exe"), "utf8")).toBe("new");
    fs.writeFileSync(path.join(target, "payload"), "old");
    const upgrade = install();
    expect(upgrade.code, upgrade.output).toBe(0);
    expect(fs.readFileSync(path.join(target, "payload"), "utf8")).toBe("new");
    expect(fs.existsSync(path.join(target, addon))).toBe(false);
    const addons = path.dirname(target);
    const installed = fs.readdirSync(addons, { withFileTypes: true })
      .filter(entry => entry.isDirectory() && fs.existsSync(path.join(addons, entry.name, `${addon}.gdextension`)))
      .map(entry => entry.name);
    const visible = installed.filter(name => !name.startsWith(".") && !fs.existsSync(path.join(addons, name, ".gdignore")));
    expect(visible).toEqual([addon]);
    const backups = installed.filter(name => name !== addon);
    expect(backups).toHaveLength(1);
    expect(fs.readFileSync(path.join(addons, backups[0], "payload"), "utf8")).toBe("old");
    const gitignore = normalized(fs.readFileSync(path.join(project, ".gitignore"), "utf8"));
    expect(gitignore).toContain(begin);
    expect(gitignore).toContain(end);
    expect(gitignore.match(new RegExp(begin.replace(/[.*+?^${}()|[\]\\]/g, "\\$&"), "g"))).toHaveLength(1);
  }, 150000);

  test(shell + " leaves the project untouched when plugin installation is skipped", () => {
    const { project, install } = fixture(shell);
    const result = install(true);
    expect(result.code, result.output).toBe(0);
    expect(fs.readdirSync(project).sort()).toEqual([".agents", ".gda", ".gitignore", "project.godot"]);
    expect(fs.existsSync(path.join(project, "addons/game-develop-autopilot"))).toBe(false);
    expect(fs.readFileSync(path.join(project, ".gda/install.json"), "utf8")).toContain("\"plugin\": false");
  }, 90000);
}

if (process.platform === "win32") {
  test("Git Bash extracts CLI and plugin with Windows tar when unzip and bsdtar are absent", () => {
    const { install, project } = fixture("bash");
    const result = install(false, "windows-tar");
    expect(result.code, result.output).toBe(0);
    expect(fs.readFileSync(path.join(project, ".gda/bin/gda.exe"), "utf8")).toBe("new");
    expect(fs.readFileSync(path.join(project, "addons/game-develop-autopilot/payload"), "utf8")).toBe("new");
  }, 90000);

  test("bash missing option value fails cleanly", () => {
    const { raw } = fixture("bash");
    const result = raw(["--version"]);
    expect(result.code).not.toBe(0);
    expect(result.output).toContain("--version requires a value");
    expect(result.output).not.toContain("unbound variable");
  }, 90000);

  test("bash rejects zip-slip entries in release archives", () => {
    const { dir, project, raw } = fixture("bash");
    const asset = `gda-${version}-windows-x64.zip`;
    const malicious = path.join(dir, "archive", asset);
    writeZip(malicious, [
      { name: "safe-entry.txt", data: Buffer.from("evil"), mtime: new Date() },
      { name: "gda.exe", data: Buffer.from("new"), mtime: new Date() },
    ]);
    const rawZip = fs.readFileSync(malicious);
    const placeholder = Buffer.from("safe-entry.txt");
    const traversal = Buffer.from("../escaped.txt");
    for (let at = rawZip.indexOf(placeholder); at >= 0; at = rawZip.indexOf(placeholder, at + traversal.length)) {
      traversal.copy(rawZip, at);
    }
    fs.writeFileSync(malicious, rawZip);
    const lines = fs.readFileSync(path.join(dir, "archive/sha256sums.txt"), "utf8")
      .split("\n").filter(line => line && !line.endsWith("  " + asset));
    lines.push(createHash("sha256").update(fs.readFileSync(malicious)).digest("hex") + "  " + asset);
    fs.writeFileSync(path.join(dir, "archive/sha256sums.txt"), lines.join("\n") + "\n");
    const result = raw(["--version", version, "--archive", "archive", "--project", project]);
    expect(result.code).not.toBe(0);
    expect(result.output).toContain("unsafe archive entry");
    expect(fs.existsSync(path.join(dir, "escaped.txt"))).toBe(false);
    expect(fs.existsSync(path.join(project, ".gda/bin/gda.exe"))).toBe(false);
    expect(fs.existsSync(path.join(project, ".gitignore"))).toBe(false);
  }, 90000);

  test("bash failed addons checksum leaves existing CLI and project unchanged", () => {
    const { dir, project, raw } = fixture("bash");
    const bin = path.join(project, ".gda/bin/gda.exe");
    fs.mkdirSync(path.dirname(bin), { recursive: true });
    fs.writeFileSync(bin, "original");
    writeZip(path.join(dir, "archive/addons.zip"), [
      { name: `addons/${addon}/${addon}.gdextension`, data: Buffer.from("tampered"), mtime: new Date() },
    ]);
    const result = raw(["--version", version, "--archive", "archive", "--project", project]);
    expect(result.code).not.toBe(0);
    expect(result.output).toContain("checksum mismatch");
    expect(fs.readFileSync(bin, "utf8")).toBe("original");
    expect(fs.existsSync(path.join(project, ".gitignore"))).toBe(false);
    expect(fs.existsSync(path.join(project, "addons"))).toBe(false);
  }, 90000);

  for (const shell of ["bash", "pwsh"]) {
    test(shell + " rejects symbolic link entries in release archives", () => {
      const { dir, project, raw } = fixture(shell);
      const asset = `gda-${version}-windows-x64.zip`;
      const malicious = path.join(dir, "archive", asset);
      writeZip(malicious, [
        { name: "link.txt", data: Buffer.from("../escaped.txt"), mtime: new Date() },
        { name: "gda.exe", data: Buffer.from("new"), mtime: new Date() },
      ]);
      const rawZip = fs.readFileSync(malicious);
      const signature = Buffer.from([0x50, 0x4b, 0x01, 0x02]);
      for (let at = rawZip.indexOf(signature); at >= 0; at = rawZip.indexOf(signature, at + 46)) {
        const nameLength = rawZip.readUInt16LE(at + 28);
        if (rawZip.subarray(at + 46, at + 46 + nameLength).toString("utf8") === "link.txt") {
          rawZip.writeUInt32LE(((0xA000 | 0o777) << 16) >>> 0, at + 38);
        }
      }
      fs.writeFileSync(malicious, rawZip);
      const lines = fs.readFileSync(path.join(dir, "archive/sha256sums.txt"), "utf8")
        .split("\n").filter(line => line && !line.endsWith("  " + asset));
      lines.push(createHash("sha256").update(fs.readFileSync(malicious)).digest("hex") + "  " + asset);
      fs.writeFileSync(path.join(dir, "archive/sha256sums.txt"), lines.join("\n") + "\n");
      const args = shell === "bash"
        ? ["--version", version, "--archive", "archive", "--project", project]
        : ["-Version", version, "-Archive", "archive", "-Project", project];
      const result = raw(args);
      expect(result.code).not.toBe(0);
      expect(result.output).toContain("unsafe archive entry");
      expect(fs.existsSync(path.join(dir, "escaped.txt"))).toBe(false);
      expect(fs.existsSync(path.join(project, ".gda/bin/gda.exe"))).toBe(false);
      expect(fs.existsSync(path.join(project, ".gitignore"))).toBe(false);
    }, 90000);
  }

  test("pwsh failed addons checksum leaves existing CLI and project unchanged", () => {
    const { dir, project, raw } = fixture("pwsh");
    const bin = path.join(project, ".gda/bin/gda.exe");
    fs.mkdirSync(path.dirname(bin), { recursive: true });
    fs.writeFileSync(bin, "original");
    writeZip(path.join(dir, "archive/addons.zip"), [
      { name: `addons/${addon}/${addon}.gdextension`, data: Buffer.from("tampered"), mtime: new Date() },
    ]);
    const result = raw(["-Version", version, "-Archive", "archive", "-Project", project]);
    expect(result.code).not.toBe(0);
    expect(result.output).toContain("checksum mismatch");
    expect(fs.readFileSync(bin, "utf8")).toBe("original");
    expect(fs.existsSync(path.join(project, ".gitignore"))).toBe(false);
    expect(fs.existsSync(path.join(project, "addons"))).toBe(false);
  }, 90000);
}
for (const shell of shells) {
  test(shell + " default install is project-only and writes the exact managed gitignore block", () => {
    const { dir, project, raw } = fixture(shell);
    const args = shell === "bash"
      ? ["--version", version, "--archive", "archive", "--project", project]
      : ["-Version", version, "-Archive", "archive", "-Project", project];
    const result = raw(args);
    expect(result.code, result.output).toBe(0);
    const marker = JSON.parse(fs.readFileSync(path.join(project, ".gda/install.json"), "utf8"));
    expect(marker).toMatchObject({ schema_version: 1, scope: "project", version, components: { cli: true, plugin: true, skills: true } });
    expect(fs.readFileSync(path.join(project, ".gda/bin/gda.exe"), "utf8")).toBe("new");
    expect(fs.readFileSync(path.join(project, "addons/game-develop-autopilot/payload"), "utf8")).toBe("new");
    expect(fs.readFileSync(path.join(project, ".gda/.gitignore"), "utf8").trim()).toBe("*");
    expect(fs.existsSync(path.join(project, ".gda/.gdignore"))).toBe(true);
    expect(fs.readFileSync(path.join(project, ".agents/skills/gda-bootstrap/SKILL.md"), "utf8")).toContain("工具入口");
    expect(fs.existsSync(path.join(dir, ".game-develop-autopilot"))).toBe(false);
    expect(fs.existsSync(path.join(dir, ".agents"))).toBe(false);
    expect(normalized(fs.readFileSync(path.join(project, ".gitignore"), "utf8"))).toBe(expectedBlock() + "\n");
  }, 90000);

  test(shell + " explicit project flag installs identically and gitignore is idempotent", () => {
    const { dir, project, raw } = fixture(shell);
    const args = shell === "bash"
      ? ["--project", project, "--version", version, "--archive", "archive"]
      : ["-Project", project, "-Version", version, "-Archive", "archive"];
    const result = raw(args);
    expect(result.code, result.output).toBe(0);
    const gitignorePath = path.join(project, ".gitignore");
    const first = normalized(fs.readFileSync(gitignorePath, "utf8"));
    expect(first).toBe(expectedBlock() + "\n");
    const second = raw(args);
    expect(second.code, second.output).toBe(0);
    expect(normalized(fs.readFileSync(gitignorePath, "utf8"))).toBe(first);
    expect(fs.existsSync(path.join(dir, ".game-develop-autopilot"))).toBe(false);
  }, 150000);

  test(shell + " gitignore upgrade preserves user rules and repairs a trailing newline", () => {
    const { dir, project, raw } = fixture(shell);
    fs.writeFileSync(path.join(project, ".gitignore"), "# my rules\n*.log\n" + begin + "\n/old-rule/\n" + end);
    const args = shell === "bash"
      ? ["--version", version, "--archive", "archive", "--project", project]
      : ["-Version", version, "-Archive", "archive", "-Project", project];
    const result = raw(args);
    expect(result.code, result.output).toBe(0);
    expect(normalized(fs.readFileSync(path.join(project, ".gitignore"), "utf8"))).toBe("# my rules\n*.log\n" + expectedBlock() + "\n");
    expect(fs.existsSync(path.join(dir, ".game-develop-autopilot"))).toBe(false);
  }, 90000);

  test(shell + " refuses a broken managed marker without rewriting the file", () => {
    const { project, raw } = fixture(shell);
    fs.writeFileSync(path.join(project, ".gitignore"), "# keep\n" + begin + "\n/orphan/\n");
    const args = shell === "bash"
      ? ["--version", version, "--archive", "archive", "--project", project]
      : ["-Version", version, "-Archive", "archive", "-Project", project];
    const result = raw(args);
    expect(result.code).not.toBe(0);
    expect(result.output).toContain("corrupt GDA managed block");
    expect(normalized(fs.readFileSync(path.join(project, ".gitignore"), "utf8"))).toBe("# keep\n" + begin + "\n/orphan/\n");
  }, 90000);

  test(shell + " no-skills install omits skill ignores and records skills false", () => {
    const { dir, project, raw } = fixture(shell);
    const args = shell === "bash"
      ? ["--no-skills", "--version", version, "--archive", "archive", "--project", project]
      : ["-NoSkills", "-Version", version, "-Archive", "archive", "-Project", project];
    const result = raw(args);
    expect(result.code, result.output).toBe(0);
    expect(normalized(fs.readFileSync(path.join(project, ".gitignore"), "utf8"))).toBe(expectedBlock(true) + "\n");
    expect(fs.existsSync(path.join(project, ".agents"))).toBe(false);
    expect(fs.readFileSync(path.join(project, ".gda/install.json"), "utf8")).toContain("\"skills\": false");
    expect(fs.existsSync(path.join(dir, ".agents"))).toBe(false);
  }, 90000);

  test(shell + " refuses installation outside a project without changing files", () => {
    const { dir, raw } = fixture(shell);
    const result = raw(["--version", version, "--archive", "archive"]);
    expect(result.code).not.toBe(0);
    expect(result.output).toContain("no Godot or Unity project found");
    expect(fs.existsSync(path.join(dir, ".game-develop-autopilot"))).toBe(false);
    expect(fs.existsSync(path.join(dir, "new project", ".gda"))).toBe(false);
    expect(fs.existsSync(path.join(dir, "new project", ".agents"))).toBe(false);
    expect(fs.existsSync(path.join(dir, "new project", ".gitignore"))).toBe(false);
    expect(fs.readFileSync(path.join(dir, "archive/sha256sums.txt"), "utf8")).toContain("addons.zip");
  }, 90000);

  test(shell + " rejects removed global flags", () => {
    const { raw } = fixture(shell);
    const args = shell === "bash"
      ? ["--scope", "global", "--version", version, "--archive", "archive"]
      : ["-Scope", "global", "-Version", version, "-Archive", "archive"];
    const result = raw(args);
    expect(result.code).not.toBe(0);
    expect(result.output.length).toBeGreaterThan(0);
  }, 90000);

  test(shell + " dry-run does not write gitignore or install files", () => {
    const { project, raw } = fixture(shell);
    const args = shell === "bash"
      ? ["--dry-run", "--version", version, "--archive", "archive", "--project", project]
      : ["-DryRun", "-Version", version, "-Archive", "archive", "-Project", project];
    const result = raw(args);
    expect(result.code, result.output).toBe(0);
    expect(result.output).toContain("[dry-run]");
    expect(fs.existsSync(path.join(project, ".gitignore"))).toBe(false);
    expect(fs.existsSync(path.join(project, ".gda"))).toBe(false);
    expect(fs.existsSync(path.join(project, ".agents"))).toBe(false);
  }, 90000);
}

for (const shell of shells) {
  test(shell + " detects a Godot project in a directory with wildcard characters", () => {
    const { dir, raw } = fixture(shell);
    const bracket = path.join(dir, "[MyGame]");
    fs.renameSync(path.join(dir, "new project"), bracket);
    const args = shell === "bash"
      ? ["--version", version, "--archive", "archive", "--project", "[MyGame]"]
      : ["-Version", version, "-Archive", "archive", "-Project", "[MyGame]"];
    const explicit = raw(shell === "bash"
      ? ["--version", version, "--archive", path.join(dir, "archive"), "--project", "[MyGame]"]
      : ["-Version", version, "-Archive", path.join(dir, "archive"), "-Project", "[MyGame]"]);
    expect(explicit.code, explicit.output).toBe(0);
    expect(fs.existsSync(path.join(bracket, ".gda/install.json"))).toBe(true);
    fs.rmSync(path.join(bracket, ".gda"), { recursive: true, force: true });
    const detected = raw(shell === "bash"
      ? ["--version", version, "--archive", path.join(dir, "archive")]
      : ["-Version", version, "-Archive", path.join(dir, "archive")], bracket);
    expect(detected.code, detected.output).toBe(0);
    expect(fs.existsSync(path.join(bracket, ".gda/install.json"))).toBe(true);
  }, 150000);

  test(shell + " rejects version values that escape cache paths or inject JSON", () => {
    for (const invalidVersion of ["../escape", '0.0.0","injected":true,"x":"']) {
      const { project, raw } = fixture(shell);
      const args = shell === "bash"
        ? ["--version", invalidVersion, "--archive", "archive", "--project", project]
        : ["-Version", invalidVersion, "-Archive", "archive", "-Project", project];
      const result = raw(args);
      expect(result.code, result.output).not.toBe(0);
      expect(result.output).toContain("invalid version");
      expect(fs.existsSync(path.join(project, ".gda"))).toBe(false);
    }
    const { dir, project, raw } = fixture(shell);
    fs.writeFileSync(path.join(dir, "archive/VERSION"), '0.0.0","injected":true\n');
    const args = shell === "bash"
      ? ["--archive", "archive", "--project", project]
      : ["-Archive", "archive", "-Project", project];
    const result = raw(args);
    expect(result.code, result.output).not.toBe(0);
    expect(result.output).toContain("invalid version");
    expect(fs.existsSync(path.join(project, ".gda/install.json"))).toBe(false);
  }, 150000);

  if (shell !== "bash") continue;
  test(shell + " cleans unpack directories and leaves no fixed unpacked path", () => {
    const { project, raw } = fixture(shell);
    const args = shell === "bash"
      ? ["--version", version, "--archive", "archive", "--project", project]
      : ["-Version", version, "-Archive", "archive", "-Project", project];
    const result = raw(args);
    expect(result.code, result.output).toBe(0);
    const cacheRoot = path.join(project, ".gda/cache");
    const leftovers: string[] = [];
    for (const entry of fs.readdirSync(cacheRoot, { withFileTypes: true })) {
      if (entry.isDirectory() && /^(?:unpacked|addons-unpacked|skills-unpacked)/.test(entry.name)) leftovers.push(entry.name);
    }
    const cliCache = path.join(cacheRoot, "cli", version, "windows-x64");
    if (fs.existsSync(cliCache)) {
      for (const entry of fs.readdirSync(cliCache, { withFileTypes: true })) {
        if (entry.isDirectory() && /^(?:unpacked|addons-unpacked|skills-unpacked)/.test(entry.name)) leftovers.push(entry.name);
      }
    }
    expect(leftovers).toEqual([]);
  }, 90000);

  if (shell !== "bash") continue;
  test(shell + " refuses concurrent install while the project lock is held", () => {
    const { project, raw } = fixture(shell);
    const lock = path.join(project, ".gda/.install.lock");
    fs.mkdirSync(lock, { recursive: true });
    const args = shell === "bash"
      ? ["--version", version, "--archive", "archive", "--project", project]
      : ["-Version", version, "-Archive", "archive", "-Project", project];
    const result = raw(args);
    expect(result.code).not.toBe(0);
    expect(result.output).toContain("another install is already running");
    expect(fs.existsSync(path.join(project, ".gda/bin/gda.exe"))).toBe(false);
    expect(fs.existsSync(path.join(project, ".gitignore"))).toBe(false);
    expect(fs.existsSync(path.join(project, ".gda/install.json"))).toBe(false);
    expect(fs.existsSync(lock)).toBe(true);
  }, 90000);
}

describe("install script targeted regressions", () => {
  test("pwsh Get-Platform recognizes WoW64 native architecture", () => {
    const source = fs.readFileSync(path.join(root, "scripts/install.ps1"), "utf8");
    const match = /function Get-Platform \{[\s\S]*?\r?\n\}/.exec(source);
    expect(match).not.toBeNull();
    const command = [
      '$env:PROCESSOR_ARCHITECTURE = "x86"',
      '$env:PROCESSOR_ARCHITEW6432 = "AMD64"',
      match![0],
      '(Get-Platform).Platform',
    ].join("\n");
    const result = Bun.spawnSync(["pwsh", "-NoProfile", "-Command", command], { timeout: 60000 });
    expect(result.exitCode, result.stderr.toString()).toBe(0);
    expect(result.stdout.toString().trim()).toBe("windows-x64");
  }, 90000);

  test("pwsh writes BOM-free update manifest JSON on PowerShell 5.1", () => {
    const source = fs.readFileSync(path.join(root, "scripts/install.ps1"), "utf8");
    const body = /function Write-UpdateManifest\([\s\S]*?\r?\n\}/.exec(source)?.[0] ?? "";
    expect(body).toContain("$utf8NoBom");
    expect(body).not.toContain("-Encoding utf8");
  });

  test("bash checksum lookup is literal and ignores regex metacharacters", () => {
    const { dir, project, raw } = fixture("bash");
    const sumsPath = path.join(dir, "archive/sha256sums.txt");
    const lines = fs.readFileSync(sumsPath, "utf8").split("\n").filter(Boolean);
    const asset = "gda-" + version + "-windows-x64.zip";
    const decoy = "0".repeat(64) + "  " + asset.replace(/\./g, "X");
    lines.splice(0, 0, decoy);
    fs.writeFileSync(sumsPath, lines.join("\n") + "\n");
    const result = raw(["--version", version, "--archive", "archive", "--project", project]);
    expect(result.code, result.output).toBe(0);
    expect(fs.existsSync(path.join(project, ".gda/bin/gda.exe"))).toBe(true);
  }, 90000);
});

function expectedUnityBlock(noSkills = false) {
  return [
    begin,
    "/.gda/",
    "/Assets/GdaUnityBridge/",
    "/Assets/.gda-install-*/",
    "/Assets/.game-develop-autopilot.old-*/",
    ...(noSkills ? [] : gdaSkills.map(name => `/.agents/skills/${name}/`)),
    end,
  ].join("\n");
}

for (const shell of shells) {
  test(shell + " installs Unity bridge into an empty Unity project and detects the backend", () => {
    const { dir, project, target, raw } = fixture(shell, "unity");
    const args = shell === "bash"
      ? ["--version", version, "--archive", "archive", "--project", project]
      : ["-Version", version, "-Archive", "archive", "-Project", project];
    const result = raw(args);
    expect(result.code, result.output).toBe(0);
    expect(result.output).toContain("installed Unity bridge");
    expect(fs.readFileSync(path.join(dir, "new project/.gda/bin/gda.exe"), "utf8")).toBe("new");
    expect(fs.readFileSync(path.join(target, "Protocol/GcpServer.cs"), "utf8")).toBe("new");
    expect(fs.readFileSync(path.join(target, "Editor/GdaUnityBootstrap.cs"), "utf8")).toBe("new");
    expect(fs.readFileSync(path.join(project, ".agents/skills/gda-bootstrap/SKILL.md"), "utf8")).toContain("工具入口");
    expect(fs.readFileSync(path.join(project, ".gda/install.json"), "utf8")).toContain("\"plugin\": true");
    expect(normalized(fs.readFileSync(path.join(project, ".gitignore"), "utf8"))).toBe(expectedUnityBlock() + "\n");
  }, 90000);

  test(shell + " upgrades the Unity bridge without nesting and keeps a backup", () => {
    const { project, target, raw } = fixture(shell, "unity");
    const args = shell === "bash"
      ? ["--version", version, "--archive", "archive", "--project", project]
      : ["-Version", version, "-Archive", "archive", "-Project", project];
    expect(raw(args).code, "initial install").toBe(0);
    fs.writeFileSync(path.join(target, "Protocol/GcpServer.cs"), "old");
    const upgrade = raw(args);
    expect(upgrade.code, upgrade.output).toBe(0);
    expect(fs.readFileSync(path.join(target, "Protocol/GcpServer.cs"), "utf8")).toBe("new");
    expect(fs.existsSync(path.join(target, "GdaUnityBridge"))).toBe(false);
    const assets = path.dirname(target);
    const backups = fs.readdirSync(assets, { withFileTypes: true })
      .filter(entry => entry.isDirectory() && entry.name.startsWith(".game-develop-autopilot.old-"));
    expect(backups).toHaveLength(1);
    expect(fs.readFileSync(path.join(assets, backups[0].name, "Protocol/GcpServer.cs"), "utf8")).toBe("old");
  }, 150000);

  test(shell + " Unity --no-plugin leaves the bridge absent and records plugin false", () => {
    const { project, raw } = fixture(shell, "unity");
    const args = shell === "bash"
      ? ["--no-plugin", "--version", version, "--archive", "archive", "--project", project]
      : ["-NoPlugin", "-Version", version, "-Archive", "archive", "-Project", project];
    const result = raw(args);
    expect(result.code, result.output).toBe(0);
    expect(fs.existsSync(path.join(project, "Assets/GdaUnityBridge"))).toBe(false);
    expect(fs.readFileSync(path.join(project, ".gda/install.json"), "utf8")).toContain("\"plugin\": false");
  }, 90000);

  test(shell + " explicit backend rejects a mismatched or ambiguous project", () => {
    const { dir, project, raw } = fixture(shell, "unity");
    const mismatch = shell === "bash"
      ? ["--backend", "godot", "--version", version, "--archive", "archive", "--project", project]
      : ["-Backend", "godot", "-Version", version, "-Archive", "archive", "-Project", project];
    const failed = raw(mismatch);
    expect(failed.code).not.toBe(0);
    expect(failed.output).toContain("does not match project markers");
    expect(fs.existsSync(path.join(project, ".gda"))).toBe(false);
    fs.writeFileSync(path.join(project, "project.godot"), "config_version=5\n");
    const ambiguous = shell === "bash"
      ? ["--version", version, "--archive", "archive", "--project", project]
      : ["-Version", version, "-Archive", "archive", "-Project", project];
    const blocked = raw(ambiguous);
    expect(blocked.code).not.toBe(0);
    expect(blocked.output).toContain("ambiguous project root");
    expect(fs.existsSync(path.join(project, ".gda"))).toBe(false);
    const forced = shell === "bash"
      ? ["--backend", "unity", "--version", version, "--archive", "archive", "--project", project]
      : ["-Backend", "unity", "-Version", version, "-Archive", "archive", "-Project", project];
    expect(raw(forced).code, "explicit backend resolves ambiguity").toBe(0);
    expect(fs.existsSync(path.join(dir, "new project/Assets/GdaUnityBridge/Protocol/GcpServer.cs"))).toBe(true);
  }, 150000);

  test(shell + " Unity dry-run reports the bridge target without writing files", () => {
    const { project, raw } = fixture(shell, "unity");
    const args = shell === "bash"
      ? ["--dry-run", "--version", version, "--archive", "archive", "--project", project]
      : ["-DryRun", "-Version", version, "-Archive", "archive", "-Project", project];
    const result = raw(args);
    expect(result.code, result.output).toBe(0);
    expect(result.output).toContain("[dry-run]");
    expect(result.output).toContain("GdaUnityBridge");
    expect(fs.existsSync(path.join(project, ".gda"))).toBe(false);
    expect(fs.existsSync(path.join(project, ".gitignore"))).toBe(false);
    expect(fs.existsSync(path.join(project, "Assets"))).toBe(false);
  }, 90000);

  test(shell + " Unity install rejects an addons.zip missing bridge sources", () => {
    const { dir, project, raw } = fixture(shell, "unity");
    const zipPath = path.join(dir, "archive/addons.zip");
    writeZip(zipPath, [
      { name: `addons/${addon}/${addon}.gdextension`, data: Buffer.from("tampered"), mtime: new Date() },
    ]);
    const lines = fs.readFileSync(path.join(dir, "archive/sha256sums.txt"), "utf8")
      .split("\n").filter(line => line && !line.endsWith("  addons.zip"));
    lines.push(createHash("sha256").update(fs.readFileSync(zipPath)).digest("hex") + "  addons.zip");
    fs.writeFileSync(path.join(dir, "archive/sha256sums.txt"), lines.join("\n") + "\n");
    const args = shell === "bash"
      ? ["--version", version, "--archive", "archive", "--project", project]
      : ["-Version", version, "-Archive", "archive", "-Project", project];
    const result = raw(args);
    expect(result.code).not.toBe(0);
    expect(result.output).toContain("did not contain unity/GdaUnityBridge");
    expect(fs.existsSync(path.join(project, "Assets"))).toBe(false);
    expect(fs.existsSync(path.join(project, ".gitignore"))).toBe(false);
  }, 90000);
}
