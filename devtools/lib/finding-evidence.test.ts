import { execFileSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";

import { expect, test } from "bun:test";

const ROOT = path.resolve(import.meta.dir, "..", "..");
const COMMON_DIR = execFileSync("git", ["rev-parse", "--git-common-dir"], {
  cwd: ROOT,
  encoding: "utf8",
}).trim();
const HANDOFF = process.env.GDA_HANDOFF_ROOT ?? path.resolve(ROOT, COMMON_DIR, "..", ".handoff");
const STATE_FILE = path.join(HANDOFF, "STATE.md");
const HAS_HANDOFF = fs.existsSync(STATE_FILE);

type Finding = { status: string; evidence?: string };

test("completed reviews require every listed finding, including non-contiguous IDs", () => {
  const fixed = { status: "verified_fixed", evidence: "devtools/lib/finding-evidence.test.ts" };
  expect(issues(["CR-01", "CR-52"], { "CR-01": fixed }, true)).toEqual(["CR-52: missing"]);
  expect(issues(["CR-52"], { "CR-52": fixed }, true)).toEqual([]);
  expect(issues(["CR-52"], { "CR-52": { status: "open" } }, true)).toEqual(["CR-52: open"]);
});

test("in-progress reviews still validate evidence for closed findings", () => {
  const ids = ["CR-07"];
  expect(issues(ids, { "CR-07": { status: "open" } }, false)).toEqual([]);
  expect(issues(ids, { "CR-07": { status: "verified_fixed" } }, false)).toEqual(["CR-07: evidence"]);
  expect(issues(ids, { "CR-07": { status: "verified_fixed", evidence: "devtools" } }, false)).toEqual(["CR-07: evidence"]);
});

function issues(ids: string[], records: Record<string, Finding | string>, completed: boolean): string[] {
  const errors: string[] = [];
  for (const id of new Set([...ids, ...Object.keys(records)])) {
    const entry = records[id];
    const status = typeof entry === "string" ? entry : entry?.status;
    if (!status) errors.push(`${id}: missing`);
    else if (status !== "verified_fixed") {
      if (completed) errors.push(`${id}: ${status}`);
    } else {
      const file = typeof entry === "object" && entry.evidence;
      if (!file || !fs.statSync(path.resolve(path.dirname(HANDOFF), file), { throwIfNoEntry: false })?.isFile()) {
        errors.push(`${id}: evidence`);
      }
    }
  }
  return errors;
}

function readBlock(file: string, key: string) {
  const text = fs.readFileSync(file, "utf8");
  const marker = `<!-- data: ${key} -->`;
  const block = text.split(marker)[1]?.split("```json")[1]?.split("```")[0];
  if (!block) throw new Error(`Missing ${key} block`);
  return JSON.parse(block);
}

const review = path.join(HANDOFF, "CODE_REVIEW.md");
test.skipIf(!HAS_HANDOFF || !fs.existsSync(review))("check current review evidence against its findings", () => {
  const state = readBlock(STATE_FILE, "state");
  expect(state.findings).toBeDefined();
  const ids = readBlock(review, "findings").findings.map((item: { id: string }) => item.id);
  expect(ids.length).toBeGreaterThan(0);
  const complete = /^status: completed\s*$/m.test(fs.readFileSync(STATE_FILE, "utf8").split("---")[1]);
  expect(issues(ids, state.findings, complete)).toEqual([]);
});
