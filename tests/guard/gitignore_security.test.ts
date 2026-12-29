import path from "node:path";

import { expect, test } from "bun:test";

const root = path.resolve(import.meta.dir, "../..");

function ignored(file: string): boolean {
  const result = Bun.spawnSync(["git", "check-ignore", "--no-index", "-q", file], { cwd: root });
  return result.exitCode === 0;
}

test(".gitignore ignores .env variants while keeping templates", () => {
  expect(ignored(".env")).toBe(true);
  expect(ignored(".env.local")).toBe(true);
  expect(ignored(".env.production")).toBe(true);
  expect(ignored(".env.dev")).toBe(true);
  expect(ignored(".env.example")).toBe(false);
  expect(ignored(".env.local.example")).toBe(false);
});
