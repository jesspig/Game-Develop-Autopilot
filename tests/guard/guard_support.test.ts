import fs from "node:fs";
import os from "node:os";
import path from "node:path";

import { expect, test } from "bun:test";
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
