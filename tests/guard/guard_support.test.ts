import fs from "node:fs";
import os from "node:os";
import path from "node:path";

import { expect, test } from "bun:test";
import { projectLocalCli } from "./project_cli";
import { walkFiles } from "./guard_support";

test("walkFiles reports symlinks instead of silently skipping them", () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), "gda-walk-symlink-"));
  try {
    const outside = path.join(root, "outside");
    const tree = path.join(root, "tree");
    fs.mkdirSync(outside, { recursive: true });
    fs.mkdirSync(tree, { recursive: true });
    fs.writeFileSync(path.join(outside, "secret.txt"), "outside-data");
    fs.writeFileSync(path.join(tree, "normal.txt"), "normal");
    fs.symlinkSync(outside, path.join(tree, "linked"), process.platform === "win32" ? "junction" : "dir");
    expect(() => walkFiles(tree)).toThrow(/symlink/);
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }
});

test("projectLocalCli copies the executable with executable permission", () => {
  const sourceDir = fs.mkdtempSync(path.join(os.tmpdir(), "gda-cli-mode-"));
  const source = path.join(sourceDir, "gda-cli-stub");
  fs.writeFileSync(source, "#!/bin/sh\n");
  fs.chmodSync(source, 0o644);
  const previous = process.cwd();
  process.chdir(sourceDir);
  try {
    const cli = projectLocalCli(source);
    try {
      expect(fs.existsSync(cli.executable)).toBe(true);
      if (process.platform !== "win32") expect(fs.statSync(cli.executable).mode & 0o111).not.toBe(0);
    } finally {
      cli.cleanup();
    }
  } finally {
    process.chdir(previous);
    fs.rmSync(sourceDir, { recursive: true, force: true });
  }
});
