import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { pathToFileURL } from "node:url";

import { expect, test } from "bun:test";

test("zip_layout_guard cleans its temp directory when a check fails", () => {
  const before = new Set(fs.readdirSync(os.tmpdir()).filter((name) => name.startsWith("gda-zip-layout-")));
  const sourcePath = path.join(import.meta.dir, "zip_layout_guard.ts");
  const source = fs.readFileSync(sourcePath, "utf8");
  const zipModule = pathToFileURL(path.resolve(import.meta.dir, "../../devtools/lib/zip.ts")).href;
  const injected = source
    .replace('"../../devtools/lib/zip"', JSON.stringify(zipModule))
    .replace("if (layout !== null) fail(", "if (true) fail(");
  const tempDir = fs.mkdtempSync(path.join(os.tmpdir(), "gda-zip-guard-test-"));
  const copy = path.join(tempDir, "zip_layout_guard_injected.ts");
  try {
    fs.writeFileSync(copy, injected, "utf8");
    const result = Bun.spawnSync(["bun", copy, "--self-test"], { cwd: import.meta.dir, timeout: 60000 });
    expect(result.exitCode, result.stderr.toString()).toBe(1);
    expect(result.stderr.toString()).toContain("writeZip produced an invalid layout");
    const leaked = fs.readdirSync(os.tmpdir())
      .filter((name) => name.startsWith("gda-zip-layout-") && !before.has(name));
    expect(leaked).toEqual([]);
  } finally {
    fs.rmSync(tempDir, { recursive: true, force: true });
  }
}, 90000);
