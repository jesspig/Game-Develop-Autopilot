import { expect, test } from "bun:test";
import fs from "node:fs";
import path from "node:path";

const parent = path.resolve(".handoff/evidence/T-16");
fs.mkdirSync(parent, { recursive: true });
const original = JSON.parse(fs.readFileSync("tests/data/test_inventory_baseline.json", "utf8"));

function fixture(base = original) {
  const executable = process.execPath.split(path.sep).join("/");
  const cwd = fs.mkdtempSync(path.join(parent, "inventory-"));
  fs.mkdirSync(path.join(cwd, "tests/guard"), { recursive: true });
  fs.mkdirSync(path.join(cwd, "tests/data"));
  for (const file of ["test_inventory_guard.ts", "guard_support.ts"]) {
    fs.copyFileSync(`tests/guard/${file}`, path.join(cwd, "tests/guard", file));
  }
  const baseline = path.join(cwd, "tests/data/test_inventory_baseline.json");
  fs.writeFileSync(baseline, JSON.stringify(base));
  function run(platform: "win32" | "linux", update: boolean, change = 0) {
    const layers: Record<string, number> = { ...base.layers };
    layers.unit += change;
    if (platform === "linux") {
      for (const [key, extra] of Object.entries<number>(base.non_windows_extra)) layers[key] += extra;
    }
    const cases: string[] = [];
    for (const [key, count] of Object.entries(layers)) {
      for (let i = 0; i < count; i++) {
        cases.push(`add_test(${key}_${i} "${executable}")`, `set_tests_properties(${key}_${i} PROPERTIES LABELS ${key})`);
      }
    }
    fs.writeFileSync(path.join(cwd, "CTestTestfile.cmake"), cases.join("\n"));
    fs.writeFileSync(path.join(cwd, "platform.ts"), `Object.defineProperty(process, "platform", { value: "${platform}" });`);
    const cmd = [process.execPath, "--preload", "./platform.ts", "tests/guard/test_inventory_guard.ts"];
    if (update) cmd.push("--update-baseline");
    const result = Bun.spawnSync({ cmd, cwd });
    if (result.exitCode !== 0 && change === 0 && base === original) console.error(result.stderr.toString());
    return result.exitCode;
  }
  return { baseline, run };
}

test("inventory preserves the common counts across two rounds of cross-platform updates", () => {
  const { baseline, run } = fixture();
  for (let round = 0; round < 2; round++) {
    for (const platform of ["linux", "win32"] as const) {
      expect(run(platform, true)).toBe(0);
      const content = fs.readFileSync(baseline, "utf8");
      fs.writeFileSync(`${baseline}.${platform}.${round}`, content);
      expect(JSON.parse(content)).toEqual(original);
      expect(run(platform === "linux" ? "win32" : "linux", false)).toBe(0);
    }
  }
  expect(run("linux", false, -1)).toBe(1);
  expect(run("win32", false, -1)).toBe(1);
  expect(run("linux", true, 1)).toBe(0);
  expect(run("win32", false, 1)).toBe(0);
}, 420000);

const small = {
  ...original, total: 8,
  layers: { guard: 1, unit: 2, boundary: 1, integration: 1, cli_unit: 1, cli_contract: 1, gcp_contract: 1 },
  groups: { "unit|boundary": 3 }, non_windows_extra: { unit: 1 },
};

for (const [name, extra] of Object.entries({
  missing: undefined, empty: {}, negative: { unit: -1 }, unknown: { bogus: 1 }, fractional: { unit: 0.5 }, excessive: { unit: 10 },
})) {
  test(`inventory refuses ${name} increments without overwriting the baseline`, () => {
    const { baseline, run } = fixture(small);
    const before = JSON.stringify({ ...small, non_windows_extra: extra });
    fs.writeFileSync(baseline, before);
    expect(run(name === "excessive" ? "linux" : "win32", true)).toBe(1);
    expect(fs.readFileSync(baseline, "utf8")).toBe(before);
  }, 30000);
}
