import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { afterEach, spyOn } from "bun:test";
import { OWNED_FILES_MANIFEST, addonDir } from "./config";

export function addonFixture() {
  const dirs: string[] = [];
  afterEach(() => {
    for (let index = dirs.length - 1; index >= 0; index -= 1) {
      try {
        fs.rmSync(dirs[index], { recursive: true, force: true });
        dirs.splice(index, 1);
      } catch {
      }
    }
  });

  function makeTempDir(prefix: string): string {
    const dir = fs.mkdtempSync(path.join(os.tmpdir(), prefix));
    dirs.push(dir);
    return dir;
  }

  function createProject() {
    const project = path.join(makeTempDir("gda-addon-project-"), "project");
    writeText(path.join(project, "project.godot"), "[application]\n");
    return { project, addon: addonDir(project) };
  }

  return { makeTempDir, createProject };
}

export function writeText(file: string, content: string): void {
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, content, "utf8");
}

export function writeManifest(addon: string, files: string[], version = "0.0.0"): void {
  writeText(path.join(addon, OWNED_FILES_MANIFEST), JSON.stringify({ schema: 1, version, files }));
}

export function captureLogs(): { logs: string[]; restore: () => void } {
  const logs: string[] = [];
  const spy = spyOn(console, "log").mockImplementation((...args: unknown[]) => {
    logs.push(args.map(String).join(" "));
  });
  return { logs, restore: () => spy.mockRestore() };
}
