import fs from "node:fs";
import path from "node:path";

export interface ProjectCli {
  executable: string;
  cwd: string;
  cleanup: () => void;
}

export function projectLocalCli(executable: string): ProjectCli {
  const tempRoot = path.join(process.cwd(), "gda_test_tmp");
  fs.mkdirSync(tempRoot, { recursive: true });
  const base = fs.mkdtempSync(path.join(tempRoot, "gda-guard-cli-"));
  const project = path.join(base, "project");
  const data = path.join(project, ".gda");
  const bin = path.join(data, "bin");
  fs.mkdirSync(bin, { recursive: true });
  fs.writeFileSync(path.join(project, "project.godot"), "config_version=5\n");
  fs.writeFileSync(path.join(data, "install.json"), JSON.stringify({
    schema_version: 1,
    scope: "project",
    version: "dev",
    components: ["cli", "plugin"],
  }));
  const localExe = path.join(bin, path.basename(executable));
  fs.copyFileSync(executable, localExe);
  fs.chmodSync(localExe, 0o755);
  return { executable: localExe, cwd: project, cleanup: () => fs.rmSync(base, { recursive: true, force: true }) };
}