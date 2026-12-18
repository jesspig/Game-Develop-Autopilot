import { expect, test } from "bun:test";
import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { writeZip } from "../../devtools/lib/zip";

const root = path.resolve(import.meta.dir, "../..");
const addon = "game-develop-autopilot";
const version = fs.readFileSync(path.join(root, "VERSION"), "utf8").trim();
const bash = process.env.GDA_TEST_BASH ?? "bash";
const shells = process.platform === "win32" ? ["bash", "pwsh"] : ["bash"];

function fixture(shell: string) {
  const parent = path.join(root, ".handoff/evidence/install");
  fs.mkdirSync(parent, { recursive: true });
  const dir = fs.mkdtempSync(path.join(parent, "local-"));
  const project = path.join(dir, "new project");
  const target = path.join(project, "addons", addon);
  fs.mkdirSync(project);
  fs.writeFileSync(path.join(project, "project.godot"), "config_version=5\n");
  const archive = path.join(dir, "archive");
  fs.mkdirSync(archive);
  const sums: string[] = [];
  function zip(name: string, files: string[]) {
    const file = path.join(archive, name);
    writeZip(file, files.map(entry => ({ name: entry, data: Buffer.from("new"), mtime: new Date() })));
    sums.push(createHash("sha256").update(fs.readFileSync(file)).digest("hex") + "  " + name);
  }
  zip(`gda-${version}-windows-x64.zip`, ["gda.exe"]);
  zip("addons.zip", [`addons/${addon}/${addon}.gdextension`, `addons/${addon}/payload`]);
  fs.writeFileSync(path.join(archive, "sha256sums.txt"), sums.join("\n") + "\n");
  function install(skip = false, fault = "") {
    const command = shell === "bash"
      ? [bash, path.join(root, "scripts/install.sh").replace(/\\/g, "/"), "--version", version, "--prefix", "bin",
         "--archive", "archive", "--project", "new project", "--no-path", ...(skip ? ["--no-plugin"] : [])]
      : ["pwsh", "-NoProfile", "-File", path.join(root, "scripts/install.ps1"), "-Version", version,
         "-Prefix", "bin", "-Archive", "archive", "-Project", "new project", "-NoPath", ...(skip ? ["-NoPlugin"] : [])];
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
          '& $args[0] -Version $env:VERSION_FOR_TEST -Archive archive -Prefix bin -Project "new project" -NoPath',
        ].join("\n"));
        command.splice(3, 0, "failure.ps1");
      }
    }
    const result = Bun.spawnSync(command, { cwd: dir, env: { ...process.env, HOME: dir, USERPROFILE: dir,
      FAULT: fault, VERSION_FOR_TEST: version, GDA_TEST_UNAME_S: "MINGW64", PROCESSOR_ARCHITECTURE: "AMD64" }, timeout: 60000 });
    return { code: result.exitCode, output: result.stdout.toString() + result.stderr.toString() };
  }
  function raw(extra: string[]) {
    const command = shell === "bash"
      ? [bash, path.join(root, "scripts/install.sh").replace(/\\/g, "/"), ...extra]
      : ["pwsh", "-NoProfile", "-File", path.join(root, "scripts/install.ps1"), ...extra];
    const result = Bun.spawnSync(command, { cwd: dir, env: { ...process.env, HOME: dir, USERPROFILE: dir,
      GDA_TEST_UNAME_S: "MINGW64", PROCESSOR_ARCHITECTURE: "AMD64" }, timeout: 60000 });
    return { code: result.exitCode, output: result.stdout.toString() + result.stderr.toString() };
  }
  return { dir, target, project, install, raw };
}

for (const shell of shells) {
  for (const state of ["empty", "restore", "restore-fails"]) {
    test(shell + " binary switch failure: " + state, () => {
      const { dir, install } = fixture(shell);
      const bin = path.join(dir, "bin");
      const exe = path.join(bin, "gda.exe");
      fs.mkdirSync(bin);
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
    }, 90000);
  }
  test(shell + " partial plugin copy keeps the previous plugin intact", () => {
    const { target, install } = fixture(shell);
    fs.mkdirSync(target, { recursive: true });
    fs.writeFileSync(path.join(target, "payload"), "original");
    const failed = install(false, "copy");
    expect(failed.code).not.toBe(0);
    expect(failed.output).toContain("failed to stage plugin");
    expect(fs.readdirSync(target)).toEqual(["payload"]);
    expect(fs.readFileSync(path.join(target, "payload"), "utf8")).toBe("original");
  }, 90000);

  test(shell + " installs into an empty project and upgrades without nesting", () => {
    const { dir, target, install } = fixture(shell);
    const result = install();
    expect(result.code, result.output).toBe(0);
    expect(fs.readFileSync(path.join(dir, "bin/gda.exe"), "utf8")).toBe("new");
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
  }, 150000);

  test(shell + " leaves the project untouched when plugin installation is skipped", () => {
    const { project, install } = fixture(shell);
    const result = install(true);
    expect(result.code, result.output).toBe(0);
    expect(fs.readdirSync(project)).toEqual(["project.godot"]);
  }, 90000);
}

if (process.platform === "win32") {
  test("Git Bash extracts CLI and plugin with Windows tar when unzip and bsdtar are absent", () => {
    const { dir, target, install } = fixture("bash");
    const result = install(false, "windows-tar");
    expect(result.code, result.output).toBe(0);
    expect(fs.readFileSync(path.join(dir, "bin/gda.exe"), "utf8")).toBe("new");
    expect(fs.readFileSync(path.join(target, "payload"), "utf8")).toBe("new");
  }, 90000);
}
for (const shell of shells) {
  test(shell + " defaults to an isolated project install without global tools or PATH edits", () => {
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
  }, 90000);

  test(shell + " refuses a default install outside a project without changing files", () => {
    const { dir, raw } = fixture(shell);
    const result = raw(["--version", version, "--archive", "archive"]);
    expect(result.code).not.toBe(0);
    expect(result.output).toContain("no Godot project found");
    expect(fs.existsSync(path.join(dir, ".game-develop-autopilot"))).toBe(false);
    expect(fs.existsSync(path.join(dir, "new project", ".gda"))).toBe(false);
    expect(fs.existsSync(path.join(dir, "new project", ".agents"))).toBe(false);
    expect(fs.readFileSync(path.join(dir, "archive/sha256sums.txt"), "utf8")).toContain("addons.zip");
  }, 90000);

  test(shell + " keeps explicit global tools out of the project when skills are skipped", () => {
    const { dir, project, raw } = fixture(shell);
    const args = shell === "bash"
      ? ["--scope", "global", "--version", version, "--archive", "archive", "--project", project, "--no-skills", "--no-path"]
      : ["-Scope", "global", "-Version", version, "-Archive", "archive", "-Project", project, "-NoSkills", "-NoPath"];
    const result = raw(args);
    expect(result.code, result.output).toBe(0);
    expect(fs.readFileSync(path.join(dir, ".game-develop-autopilot/bin/gda.exe"), "utf8")).toBe("new");
    expect(fs.existsSync(path.join(project, ".gda"))).toBe(false);
    expect(fs.existsSync(path.join(project, ".agents"))).toBe(false);
    expect(fs.readFileSync(path.join(project, "addons/game-develop-autopilot/payload"), "utf8")).toBe("new");
  }, 90000);
}