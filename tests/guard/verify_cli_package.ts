import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { readZip } from "../../devtools/lib/zip";

function run(cmd: string[], cwd?: string): string {
  const result = Bun.spawnSync(cmd, { timeout: 30000, cwd });
  if (result.exitCode !== 0) throw new Error(`${path.basename(cmd[0])} failed: ${result.stderr}`);
  return result.stdout.toString().trim();
}

function verify(archive: string, built: string) {
  if (!archive || !fs.existsSync(archive)) throw new Error("Missing CLI archive");
  if (!built || !fs.existsSync(built)) throw new Error("Missing built CLI");
  const version = fs.readFileSync(path.resolve(import.meta.dir, "../../VERSION"), "utf8").trim();
  const zip = archive.endsWith(".zip");
  const name = zip ? "gda.exe" : "gda";
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "gda-package-"));
  try {
    const binary = path.join(dir, name);
    if (zip) {
      const entries = readZip(archive);
      if (entries.length !== 1 || entries[0].name !== name) throw new Error("Unexpected CLI archive contents");
      fs.writeFileSync(binary, entries[0].data);
    } else {
      if (run(["tar", "-tzf", archive]) !== name) throw new Error("Unexpected CLI archive contents");
      run(["tar", "-xzf", archive, "-C", dir, name]);
    }
    if (!fs.lstatSync(binary).isFile() || !fs.readFileSync(binary).equals(fs.readFileSync(built))) {
      throw new Error("CLI archive differs from build");
    }
    const response = JSON.parse(run([binary, "--version"]));
    if (!response.ok || response.data?.version !== version) throw new Error(`Expected CLI version ${version}`);
    const project = path.join(dir, "project");
    const binDir = path.join(project, ".gda", "bin");
    fs.mkdirSync(binDir, { recursive: true });
    const projectBinary = path.join(binDir, name);
    fs.copyFileSync(binary, projectBinary);
    fs.chmodSync(projectBinary, 0o755);
    fs.writeFileSync(path.join(project, "project.godot"), "config_version=5\n");
    fs.writeFileSync(
      path.join(project, ".gda", "install.json"),
      JSON.stringify({ schema_version: 1, scope: "project", version: "dev", components: ["cli", "plugin"] }),
    );
    run([projectBinary, "driver", "describe", "--backend", "godot"], project);
    console.log(`Verified ${path.basename(archive)} (${version})`);
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
}

verify(process.argv[2], process.argv[3]);
