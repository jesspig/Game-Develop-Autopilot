import { expect, test } from "bun:test";
import fs from "node:fs";
import path from "node:path";

const exe = process.env.GDA_TEST_EXE ?? path.resolve("build/debug", process.platform === "win32" ? "gda.exe" : "gda");
const parent = path.resolve(".handoff/evidence/T-15");
fs.mkdirSync(parent, { recursive: true });
const dir = fs.mkdtempSync(path.join(parent, "compare-"));
const file = path.join(dir, "golden.jsonl");
fs.copyFileSync("tests/data/cli_golden/golden.jsonl", file);
const version = fs.readFileSync(file, "utf8").trim().split("\n").map(line => JSON.parse(line)).find(item => item.id === "root.version");
expect(version).toBeDefined();
for (const item of [
  { ...version, id: "wrong.multiple", exit: 99, stdout: "wrong", stderr: "wrong" },
  { ...version, id: "wrong.stdout", stdout: "wrong" },
]) fs.appendFileSync(file, "\n" + JSON.stringify(item));

function compare(limit?: string, filter = "^(root[.]version|wrong[.].*)$") {
  const report = path.join(dir, `${crypto.randomUUID()}.json`);
  const cmd = [process.execPath, "tests/cli/golden_compare.ts", "--exe", exe, "--golden", dir, "--filter", filter, "--report", report];
  if (limit !== undefined) cmd.push("--max-diffs", limit);
  const result = Bun.spawnSync({ cmd, timeout: 85000, env: { ...process.env, GDA_GOLDEN_ROOT: dir } });
  return { report, exit: result.exitCode, stderr: result.stderr.toString() };
}

for (const limit of ["0", "1", undefined]) {
  test(`Golden counts all failing cases before limiting details to ${limit}`, () => {
    const { report, exit } = compare(limit);
    const data = JSON.parse(fs.readFileSync(report, "utf8"));
    expect(data).toMatchObject({ total: 3, passed: 1, failed: 2, exit_mismatch: 1, stdout_mismatch: 2, stderr_mismatch: 1 });
    expect(data.diffs).toHaveLength(limit === undefined ? 4 : Number(limit));
    expect(exit).toBe(1);
  }, 90000);
}

test("Golden accepts a matching record without details", () => {
  expect(compare("0", "^root[.]version$").exit).toBe(0);
}, 30000);

for (const limit of ["-1", "oops", "0.5", "Infinity", "", "9007199254740992"]) {
  test(`Golden rejects invalid --max-diffs ${JSON.stringify(limit)} before comparison`, () => {
    const result = compare(limit, "^root[.]version$");
    expect(result.exit).not.toBe(0);
    expect(result.stderr).toContain("--max-diffs");
    expect(fs.existsSync(result.report)).toBe(false);
  });
}
