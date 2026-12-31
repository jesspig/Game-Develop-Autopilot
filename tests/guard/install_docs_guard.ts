import fs from "node:fs";
import os from "node:os";
import path from "node:path";

import { ROOT, decodeUtf8Strict, readBytes } from "./guard_support";

const INSTALL_PATH = path.join(ROOT, "INSTALL.md");
const SHELL_PATH = path.join(ROOT, "scripts", "install.sh");
const POWERSHELL_PATH = path.join(ROOT, "scripts", "install.ps1");
const TUI_PATH = path.join(ROOT, "devtools", "tui.ts");

type Contract = {
  shellFlags: Set<string>; powershellFlags: Set<string>; documentFlags: Set<string>;
  shellDefaultVerify: boolean; powershellDefaultVerify: boolean;
  shellDefaultPlugin: boolean; powershellDefaultPlugin: boolean;
  shellDefaultProjectSkills: boolean; powershellDefaultProjectSkills: boolean;
  scriptUsesSudo: boolean; scriptWritesSystemDir: boolean;
  scriptWritesGlobalSkillDir: boolean; scriptModifiesPath: boolean;
  shellProjectOnly: boolean; powershellProjectOnly: boolean;
  shellGitignoreBlock: boolean; powershellGitignoreBlock: boolean;
  shellMarkerOnce: boolean; powershellMarkerOnce: boolean;
  shellUnityBackend: boolean; powershellUnityBackend: boolean; documentUnityInstall: boolean;
  documentMentionsVerify: boolean; documentMentionsNoElevation: boolean;
  documentMentionsLoopback: boolean; documentMentionsProjectPaths: boolean;
  documentMentionsGitignoreBlock: boolean; documentMentionsProjectLogs: boolean;
  documentForbidsGlobalInstall: boolean; documentMentionsAddonPath: boolean;
  documentManualPluginChecksum: boolean;
  shellMissingManifestFails: boolean; powershellMissingManifestFails: boolean;
  tuiDeployReplacesAddon: boolean;
};

function readText(file: string): string | null {
  try { return decodeUtf8Strict(readBytes(file)); } catch { return null; }
}

function flagsFromShell(text: string): Set<string> {
  const found = new Set<string>();
  for (const m of text.matchAll(/--[a-z][a-z-]*/g)) found.add(m[0]);
  return found;
}

function flagsFromPowershell(text: string): Set<string> {
  const found = new Set<string>();
  for (const m of text.matchAll(/\[switch\]\$([A-Za-z]+)/g)) found.add("-" + m[1]);
  for (const name of ["Project", "Archive", "Skills", "SkillsProject", "NoSkills", "NoPlugin", "SkipChecksum", "DryRun"]) {
    if (new RegExp("\\$" + name + "\\b").test(text)) found.add("-" + name);
  }
  return found;
}

function flagsFromDocument(text: string): Set<string> {
  const found = new Set<string>();
  for (const m of text.matchAll(/`(--[a-z][a-z-]*)/g)) found.add(m[1]);
  return found;
}

function gitignoreExampleFromDocument(install: string): string[] | null {
  const match = /```gitignore\r?\n([\s\S]*?)\r?\n```/.exec(install);
  return match === null ? null : match[1].split(/\r?\n/);
}

function scriptGitignoreContract(shell: string, powershell: string): { lines: string[]; errors: string[] } {
  const errors: string[] = [];
  const shellBegin = /GITIGNORE_BEGIN="([^"]+)"/.exec(shell)?.[1] ?? "";
  const shellEnd = /GITIGNORE_END="([^"]+)"/.exec(shell)?.[1] ?? "";
  const psBegin = /\$GitignoreBegin = "([^"]+)"/.exec(powershell)?.[1] ?? "";
  const psEnd = /\$GitignoreEnd = "([^"]+)"/.exec(powershell)?.[1] ?? "";
  const shellSkills = /GDA_SKILLS=\(([^)]+)\)/.exec(shell)?.[1]?.trim().split(/\s+/) ?? [];
  const psSkills = /\$GdaSkills = @\(([^)]+)\)/.exec(powershell)?.[1]
    ?.match(/"[^"]+"/g)?.map((item) => item.slice(1, -1)) ?? [];
  if (shellBegin === "" || shellBegin !== psBegin) {
    errors.push("install.sh and install.ps1 must share the same GDA managed begin marker");
  }
  if (shellEnd === "" || shellEnd !== psEnd) {
    errors.push("install.sh and install.ps1 must share the same GDA managed end marker");
  }
  if (shellSkills.length === 0 || JSON.stringify(shellSkills) !== JSON.stringify(psSkills)) {
    errors.push("install.sh and install.ps1 must declare the same project skill books");
  }
  const common = [
    "/.gda/",
    "/addons/game-develop-autopilot/",
    "/addons/.gda-install-*/",
    "/addons/.game-develop-autopilot.old-*/",
  ];
  for (const line of common) {
    const hasShellEntry = shell.includes("printf '" + line + "\n'") || shell.includes("printf '" + line + "\\n'");
    if (!hasShellEntry || !powershell.includes("$block.Add(\"" + line + "\")")) {
      errors.push("install scripts omit the common .gitignore entry " + line);
    }
  }
  return {
    lines: [shellBegin, ...common, ...shellSkills.map((skill) => "/.agents/skills/" + skill + "/"), shellEnd],
    errors,
  };
}

function contract(root: string): Contract {
  const install = readText(path.join(root, "INSTALL.md")) ?? "";
  const shell = readText(path.join(root, "scripts", "install.sh")) ?? "";
  const powershell = readText(path.join(root, "scripts", "install.ps1")) ?? "";
  const tui = readText(path.join(root, "devtools", "tui.ts")) ?? "";
  const docLower = install.toLowerCase();
  const scripts = shell + "\n" + powershell;
  return {
    shellFlags: flagsFromShell(shell),
    powershellFlags: flagsFromPowershell(powershell),
    documentFlags: flagsFromDocument(install),
    shellDefaultVerify: /NO_VERIFY=0/.test(shell),
    powershellDefaultVerify: /\[switch\]\$SkipChecksum/.test(powershell),
    shellDefaultPlugin: /NO_PLUGIN=0/.test(shell),
    powershellDefaultPlugin: /\[switch\]\$NoPlugin/.test(powershell),
    shellDefaultProjectSkills: /if \[ (?:-z "\$NO_SKILLS"|"\$NO_SKILLS" -eq 0) \]; then SKILLS_MODE="project"; fi/.test(shell),
    powershellDefaultProjectSkills: /if \(\$Skills -or -not \$NoSkills\) \{ \$SkillsProject = \$true \}/.test(powershell),
    scriptUsesSudo: /\bsudo\b|RunAs Administrator|Start-Process[^\n]+-Verb\s+RunAs/i.test(scripts),
    scriptWritesSystemDir: /\/usr\/local\/bin|C:\\Program Files/.test(scripts),
    scriptWritesGlobalSkillDir: /\$HOME\/\.agents\/skills|Join-Path \$HOME ['\"]\.agents/.test(scripts),
    scriptModifiesPath: /export PATH=|SetEnvironmentVariable\("Path"/.test(scripts),
    shellProjectOnly: /DATA_ROOT="\$PROJECT\/\.gda"/.test(shell) && /PREFIX="\$DATA_ROOT\/bin"/.test(shell) &&
      /SKILLS_DIR="\$PROJECT\/\.agents\/skills"/.test(shell) &&
      !/^\s*--(?:scope|prefix|no-path)\)/m.test(shell),
    powershellProjectOnly: /Join-Path \$Project ".gda"/.test(powershell) && /Join-Path \$dataRoot "bin"/.test(powershell) &&
      /Join-Path \$Project \".agents/.test(powershell) && !/\-Scope|\-Prefix|\-NoPath/.test(powershell),
    shellGitignoreBlock: /GITIGNORE_BEGIN=/.test(shell) && /GITIGNORE_END=/.test(shell) &&
      /printf '\/\.gda\//.test(shell) && /addons\/game-develop-autopilot/.test(shell) &&
      /\.agents\/skills\/\$skill\//.test(shell) && /corrupt GDA managed block/.test(shell),
    powershellGitignoreBlock: /GitignoreBegin =/.test(powershell) && /GitignoreEnd =/.test(powershell) &&
      /\$block\.Add\("\/\.gda\/"\)/.test(powershell) &&
      /\$block\.Add\("\/addons\/game-develop-autopilot\/"\)/.test(powershell) &&
      /\$block\.Add\("\/\.agents\/skills\/\$skill\/"\)/.test(powershell) &&
      /corrupt GDA managed block/.test(powershell),
    shellMarkerOnce: (shell.match(/write_project_marker /g) ?? []).length === 1 &&
      /write_project_marker "\$PLUGIN_READY" "\$SKILLS_READY"/.test(shell),
    powershellMarkerOnce: (powershell.match(/Write-ProjectMarker /g) ?? []).length === 1 &&
      /Write-ProjectMarker \$pluginReady \$skillsReady/.test(powershell),
    shellUnityBackend: /--backend\)/.test(shell) && /ProjectSettings\/ProjectVersion\.txt/.test(shell) &&
      /Assets\/GdaUnityBridge/.test(shell),
    powershellUnityBackend: /\[string\]\$Backend/.test(powershell) && /ProjectSettings\/ProjectVersion\.txt/.test(powershell) &&
      /Assets[\\/]GdaUnityBridge/.test(powershell),
    documentUnityInstall: install.includes("--backend") && install.includes("Assets/GdaUnityBridge") &&
      install.includes("ProjectSettings/ProjectVersion.txt"),
    documentMentionsVerify: docLower.includes("checksum"),
    documentMentionsNoElevation: docLower.includes("never use `sudo`") || docLower.includes("administrator rights"),
    documentMentionsLoopback: docLower.includes("loopback"),
    documentMentionsProjectPaths: docLower.includes("<project>/.gda/bin/gda") && docLower.includes(".agents/skills"),
    documentMentionsGitignoreBlock: docLower.includes(".gitignore") && docLower.includes("managed block"),
    documentMentionsProjectLogs: docLower.includes("<project>/.gda/logs/") &&
      ["operations", "cli", "editor-output", "debugger"].every(k => docLower.includes(k)),
    documentForbidsGlobalInstall: /there is no (--scope global|global cli|global skill directory|machine-wide installation)/i.test(install.replace(/`/g, "")) &&
      !/--scope global\b/i.test(install.replace(/`/g, "").replace(/no --scope global|there is no --scope global/gi, "")),
    documentMentionsAddonPath: docLower.includes("addons/game-develop-autopilot"),
    documentManualPluginChecksum: install.includes("grep '  addons.zip$' sha256sums.txt | sha256sum -c -") &&
      install.includes("Get-FileHash addons.zip -Algorithm SHA256"),
    shellMissingManifestFails: /checksum file missing/.test(shell) && /\[ ! -f "\$sums" \]/.test(shell),
    powershellMissingManifestFails: /checksum file missing/.test(powershell) && /Test-Path \$Sums/.test(powershell),
    tuiDeployReplacesAddon:
      tui.includes("addons/game-develop-autopilot") && tui.includes("旧版本保留为备份") && !/\.godot 与 addons/.test(tui),
  };
}
function check(root: string): string[] {
  const errors: string[] = [];
  const data = contract(root);
  const requiredShell = ["--project", "--archive", "--no-plugin", "--no-skills", "--skip-checksum", "--dry-run"];
  const requiredPowershell = ["-Project", "-NoPlugin", "-NoSkills", "-SkipChecksum", "-DryRun"];
  const requiredDocument = ["--skip-checksum"];
  for (const flag of requiredShell) if (!data.shellFlags.has(flag)) errors.push("install.sh missing flag: " + flag);
  for (const flag of requiredPowershell) if (!data.powershellFlags.has(flag)) errors.push("install.ps1 missing flag: " + flag);
  for (const flag of requiredDocument) if (!data.documentFlags.has(flag)) errors.push("INSTALL.md missing flag: " + flag);
  for (const flag of ["--scope", "--prefix", "--no-path"]) if (data.shellFlags.has(flag)) errors.push("install.sh still supports removed flag: " + flag);
  for (const flag of ["-Scope", "-Prefix", "-NoPath"]) if (data.powershellFlags.has(flag)) errors.push("install.ps1 still supports removed flag: " + flag);
  if (!data.shellDefaultVerify) errors.push("install.sh does not default to checksum verification");
  if (!data.powershellDefaultVerify) errors.push("install.ps1 does not default to checksum verification");
  if (!data.shellDefaultPlugin) errors.push("install.sh does not default to plugin install");
  if (!data.powershellDefaultPlugin) errors.push("install.ps1 does not default to plugin install");
  if (!data.shellDefaultProjectSkills) errors.push("install.sh does not install project skills by default");
  if (!data.powershellDefaultProjectSkills) errors.push("install.ps1 does not install project skills by default");
  if (data.scriptUsesSudo) errors.push("installer scripts must not use sudo or elevation");
  if (data.scriptWritesSystemDir) errors.push("installer scripts must not write system directories");
  if (data.scriptWritesGlobalSkillDir) errors.push("installer scripts must not write global skill directories");
  if (data.scriptModifiesPath) errors.push("installer scripts must not modify PATH");
  if (!data.shellProjectOnly) errors.push("install.sh is not strictly project-local");
  if (!data.powershellProjectOnly) errors.push("install.ps1 is not strictly project-local");
  if (!data.shellGitignoreBlock) errors.push("install.sh lacks the complete managed .gitignore block");
  if (!data.powershellGitignoreBlock) errors.push("install.ps1 lacks the complete managed .gitignore block");
  if (!data.shellMarkerOnce) errors.push("install.sh must write the installation marker exactly once at the end");
  if (!data.powershellMarkerOnce) errors.push("install.ps1 must write the installation marker exactly once at the end");
  if (!data.shellUnityBackend) errors.push("install.sh lacks Unity backend detection or bridge installation");
  if (!data.powershellUnityBackend) errors.push("install.ps1 lacks Unity backend detection or bridge installation");
  if (!data.documentUnityInstall) errors.push("INSTALL.md omits the dual-backend one-click installer contract");
  if (!data.documentMentionsVerify) errors.push("INSTALL.md omits checksum verification");
  if (!data.documentMentionsNoElevation) errors.push("INSTALL.md omits the no-elevation rule");
  if (!data.documentMentionsLoopback) errors.push("INSTALL.md omits the loopback rule");
  if (!data.documentMentionsProjectPaths) errors.push("INSTALL.md omits project-local install paths");
  if (!data.documentMentionsGitignoreBlock) errors.push("INSTALL.md omits the managed .gitignore block");
  if (!data.documentMentionsProjectLogs) errors.push("INSTALL.md omits the four project log classes");
  if (!data.documentForbidsGlobalInstall) errors.push("INSTALL.md must forbid --scope global and global CLI/skills");
  if (!data.documentMentionsAddonPath) errors.push("INSTALL.md omits the project addon path");
  if (!data.documentManualPluginChecksum) errors.push("INSTALL.md manual plugin path omits checksum verification");
  if (!data.shellMissingManifestFails) errors.push("install.sh must fail when the checksum manifest is missing");
  if (!data.powershellMissingManifestFails) errors.push("install.ps1 must fail when the checksum manifest is missing");
  if (!data.tuiDeployReplacesAddon) errors.push("devtools/tui.ts Release deploy prompt must describe addon replacement with backup");
  for (const [label, file] of [["install.sh", SHELL_PATH], ["install.ps1", POWERSHELL_PATH], ["INSTALL.md", INSTALL_PATH]] as const) {
    const text = readText(file) ?? "";
    for (const forbidden of ["ATOMGIT", "GDA_ATOMGIT_BASE"]) {
      if (text.includes(forbidden)) errors.push(label + " still references " + forbidden);
    }
  }
  const gitignore = scriptGitignoreContract(
    readText(path.join(root, "scripts", "install.sh")) ?? "",
    readText(path.join(root, "scripts", "install.ps1")) ?? "",
  );
  for (const item of gitignore.errors) errors.push(item);
  const example = gitignoreExampleFromDocument(readText(path.join(root, "INSTALL.md")) ?? "");
  if (example === null) errors.push("INSTALL.md B4 omits the gitignore example block");
  else if (example.join("\n") !== gitignore.lines.join("\n")) {
    errors.push("INSTALL.md B4 .gitignore example does not match install script constants");
  }
  return errors;
}

function runSelfTests(): number {
  const temp = fs.mkdtempSync(path.join(os.tmpdir(), "gda-install-docs-"));
  try {
    fs.mkdirSync(path.join(temp, "scripts"), { recursive: true });
    fs.mkdirSync(path.join(temp, "devtools"), { recursive: true });
    const goodShell = [
      "NO_VERIFY=0", "NO_PLUGIN=0",
      "if [ -z \"$NO_SKILLS\" ]; then SKILLS_MODE=\"project\"; fi",
      "DATA_ROOT=\"$PROJECT/.gda\"", "PREFIX=\"$DATA_ROOT/bin\"",
      "SKILLS_DIR=\"$PROJECT/.agents/skills\"",
      "case \"$1\" in",
      "  --project) shift ;;", "  --archive) shift ;;", "  --no-plugin) shift ;;",
      "  --no-skills) shift ;;", "  --skip-checksum) shift ;;", "  --dry-run) shift ;;",
      "  --backend) shift ;;", "ProjectSettings/ProjectVersion.txt", "/Assets/GdaUnityBridge/",
      "esac",
      "GDA_SKILLS=(gda-bootstrap gda-command-composition gda-project-authoring gda-project-restructure gda-runtime-verification gda-safe-operations)",
      "GITIGNORE_BEGIN=\"# >>> GDA managed (project install) >>>\"",
      "GITIGNORE_END=\"# <<< GDA managed (project install) <<<\"",
      "printf '/.gda/\n'",
      "printf '/addons/game-develop-autopilot/\n'",
      "printf '/addons/.gda-install-*/\n'",
      "printf '/addons/.game-develop-autopilot.old-*/\n'",
      "printf '/.agents/skills/$skill/\n'",
      "fail \"corrupt GDA managed block\"",
      "write_project_marker \"$PLUGIN_READY\" \"$SKILLS_READY\"",
      "if [ ! -f \"$sums\" ]; then",
      "  fail \"checksum file missing: $sums\"", "fi", "",
    ].join("\n");
    const goodPowershell = [
      "param(", "  [string]$Project = \"\"",
      "  [string]$Backend = \"\"", "ProjectSettings/ProjectVersion.txt", "$block.Add(\"/Assets/GdaUnityBridge/\")",
      "  [switch]$Skills,", "  [switch]$SkillsProject,",
      "  [switch]$NoPlugin,", "  [switch]$NoSkills,", "  [switch]$SkipChecksum,", "  [switch]$DryRun", ")",
      "if ($Skills -or -not $NoSkills) { $SkillsProject = $true }",
      "$dataRoot = Join-Path $Project \".gda\"",
      "$prefix = Join-Path $dataRoot \"bin\"",
      "$skillsDir = Join-Path $Project \".agents\"",
      "$GitignoreBegin = \"# >>> GDA managed (project install) >>>\"",
      '$GdaSkills = @("gda-bootstrap", "gda-command-composition", "gda-project-authoring", "gda-project-restructure", "gda-runtime-verification", "gda-safe-operations")',
      "$GitignoreEnd = \"# <<< GDA managed (project install) <<<\"",
      "$block.Add(\"/.gda/\")",
      "$block.Add(\"/addons/game-develop-autopilot/\")",
      "$block.Add(\"/addons/.gda-install-*/\")",
      "$block.Add(\"/addons/.game-develop-autopilot.old-*/\")",
      "$block.Add(\"/.agents/skills/$skill/\")",
      "throw \"corrupt GDA managed block\"",
      "Write-ProjectMarker $pluginReady $skillsReady",
      "function Assert-Checksum([string]$File, [string]$Sums) {",
      "  if (-not (Test-Path $Sums)) {", "    throw \"checksum file missing: $Sums\"", "  }", "}", "",
    ].join("\n");
    const goodDocument = [
      "Use `--project` `--no-skills` `--skip-checksum`.",
      "Never use sudo or administrator rights. Keep the port on loopback only.",
      "Install into <project>/.gda/bin/gda, <project>/addons/game-develop-autopilot and <project>/.agents/skills; verify sha256sums.txt.",
      "Use --backend for Godot or Unity; Unity installs Assets/GdaUnityBridge and detects ProjectSettings/ProjectVersion.txt.",
      "The project .gitignore has a managed block for GDA-managed files.",
      "```gitignore",
      "# >>> GDA managed (project install) >>>",
      "/.gda/",
      "/addons/game-develop-autopilot/",
      "/addons/.gda-install-*/",
      "/addons/.game-develop-autopilot.old-*/",
      "/.agents/skills/gda-bootstrap/",
      "/.agents/skills/gda-command-composition/",
      "/.agents/skills/gda-project-authoring/",
      "/.agents/skills/gda-project-restructure/",
      "/.agents/skills/gda-runtime-verification/",
      "/.agents/skills/gda-safe-operations/",
      "# <<< GDA managed (project install) <<<",
      "```",
      "There is no --scope global, no global CLI and no global skill directory.",
      "Project logs live in <project>/.gda/logs/: operations, cli, editor-output and debugger.",
      "grep '  addons.zip$' sha256sums.txt | sha256sum -c -",
      "$expected = (Get-FileHash addons.zip -Algorithm SHA256).Hash.ToLower()", "",
    ].join("\n");
    const goodTui = [
      "message: `Release 部署会替换 addons/game-develop-autopilot，旧版本保留为备份，继续？`, ", "",
    ].join("\n");
    fs.writeFileSync(path.join(temp, "scripts", "install.sh"), goodShell, "utf8");
    fs.writeFileSync(path.join(temp, "scripts", "install.ps1"), goodPowershell, "utf8");
    fs.writeFileSync(path.join(temp, "INSTALL.md"), goodDocument, "utf8");
    fs.writeFileSync(path.join(temp, "devtools", "tui.ts"), goodTui, "utf8");
    const baseline = check(temp);
    if (baseline.length > 0) {
      for (const item of baseline) console.error("self-test FAIL: baseline: " + item);
      return 1;
    }
    const badCases: Array<[string, string, string, string, string, string?]> = [
      ["missing shell flag", goodShell.replace("--skip-checksum", "--unknown"), goodPowershell, goodDocument, goodTui],
      ["skip by default", goodShell.replace("NO_VERIFY=0", "NO_VERIFY=1"), goodPowershell, goodDocument, goodTui],
      ["elevation", goodShell + "\nsudo cp x y\n", goodPowershell, goodDocument, goodTui],
      ["global scope flag", goodShell + "\n--scope) shift ;;\n", goodPowershell, goodDocument, goodTui],
      ["global skills dir", goodShell + "\nSKILLS_DIR=`$HOME/.agents/skills`\n", goodPowershell, goodDocument, goodTui],
      ["PATH edit", goodShell + "\nexport PATH=`$PREFIX:$PATH`\n", goodPowershell, goodDocument, goodTui],
      ["missing gitignore marker", goodShell.replace("GITIGNORE_END=\"# <<< GDA managed (project install) <<<\"", ""), goodPowershell, goodDocument, goodTui],
      ["marker twice", goodShell.replace("write_project_marker \"$PLUGIN_READY\" \"$SKILLS_READY\"", 'write_project_marker false false\nwrite_project_marker "$PLUGIN_READY" "$SKILLS_READY"'), goodPowershell, goodDocument, goodTui, "install.sh must write the installation marker exactly once"],
      ["powershell marker twice", goodShell, goodPowershell + "Write-ProjectMarker $pluginReady $skillsReady\n", goodDocument, goodTui, "install.ps1 must write the installation marker exactly once"],
      ["shell missing Unity backend", goodShell.replace("ProjectSettings/ProjectVersion.txt", ""), goodPowershell, goodDocument, goodTui, "install.sh lacks Unity backend"],
      ["doc missing Unity backend", goodShell, goodPowershell, goodDocument.replace("--backend", ""), goodTui, "INSTALL.md omits the dual-backend"],
      ["doc missing flag", goodShell, goodPowershell, goodDocument.replace("--skip-checksum", ""), goodTui],
      ["doc allows non-loopback", goodShell, goodPowershell, goodDocument.replace("loopback only", "a public address"), goodTui],
      ["doc missing manual checksum", goodShell, goodPowershell, goodDocument.replace("sha256sum -c -", "true"), goodTui],
      ["doc allows global install", goodShell, goodPowershell, goodDocument.replace("There is no --scope global, no global CLI and no global skill directory.", "Use --scope global for a global CLI."), goodTui],
      ["doc allows quoted global install", goodShell, goodPowershell, goodDocument + "Use `--scope global` for a global CLI.\n", goodTui],
      ["doc missing project logs", goodShell, goodPowershell, goodDocument.replace("operations, cli, editor-output and debugger", "one shared log"), goodTui],
      ["doc missing gitignore block", goodShell, goodPowershell, goodDocument.replace("managed block", "optional ignore"), goodTui],
      ["shell allows missing manifest", goodShell.replace('fail "checksum file missing: $sums"', 'return 0 #'), goodPowershell, goodDocument, goodTui],
      ["powershell allows missing manifest", goodShell, goodPowershell.replace('throw "checksum file missing: $Sums"', 'Write-Warning "skipping" #'), goodDocument, goodTui],
      ["tui still claims cleanup", goodShell, goodPowershell, goodDocument, goodTui.replace("旧版本保留为备份", "清理 .godot")],
      ["doc gitignore skills drift", goodShell, goodPowershell, goodDocument.replace("gda-command-composition", "gda-editor"), goodTui, "INSTALL.md B4 .gitignore example does not match install script constants"],
      ["doc gitignore marker drift", goodShell, goodPowershell, goodDocument.replace("# >>> GDA managed (project install) >>>", "# >>> GDA managed: project-local install"), goodTui, "INSTALL.md B4 .gitignore example does not match install script constants"],
    ];
    for (const [name, shellText, powershellText, docText, tuiText, expectedError] of badCases) {
      fs.writeFileSync(path.join(temp, "scripts", "install.sh"), shellText, "utf8");
      fs.writeFileSync(path.join(temp, "scripts", "install.ps1"), powershellText, "utf8");
      fs.writeFileSync(path.join(temp, "INSTALL.md"), docText, "utf8");
      fs.writeFileSync(path.join(temp, "devtools", "tui.ts"), tuiText, "utf8");
      const errors = check(temp);
      if (errors.length === 0) {
        console.error("self-test FAIL: " + name + ": no violation detected");
        return 1;
      }
      if (expectedError !== undefined && !errors.some((item) => item.includes(expectedError))) {
        console.error("self-test FAIL: " + name + ": missing " + expectedError + " in " + JSON.stringify(errors));
        return 1;
      }
      console.log("install-docs-guard self-test OK: " + name + ": " + errors[0]);
    }
    console.log("install-docs-guard self-test OK");
    return 0;
  } finally {
    fs.rmSync(temp, { recursive: true, force: true });
  }
}

function main(): number {
  const args = process.argv.slice(2);
  if (args.length === 1 && args[0] === "--self-test") return runSelfTests();
  if (args.length > 0) {
    console.error("usage: install_docs_guard.ts [--self-test]");
    return 2;
  }
  for (const file of [INSTALL_PATH, SHELL_PATH, POWERSHELL_PATH, TUI_PATH]) {
    if (!fs.existsSync(file)) {
      console.error("install-docs-guard: missing " + path.relative(ROOT, file));
      return 2;
    }
  }
  const errors = check(ROOT);
  if (errors.length > 0) {
    for (const item of errors) console.error("install-docs-guard: " + item);
    return 1;
  }
  console.log("install-docs-guard: OK");
  return 0;
}

process.exitCode = main();