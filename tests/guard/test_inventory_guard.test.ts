import { expect, test } from "bun:test";
import { checkMinimums, inventory } from "./test_inventory_guard";
import baseline from "../data/test_inventory_baseline.json";

const sample = { name: "example", command: ["test"], properties: [{ name: "LABELS", value: ["unit"] }] };

test("allow new tests but reject losses below the platform floor", () => {
  for (const windows of [true, false]) {
    const counts = new Map(Object.entries(baseline.minimum));
    if (!windows) {
      for (const [layer, extra] of Object.entries(baseline.non_windows_extra)) counts.set(layer, counts.get(layer)! + extra);
    }
    checkMinimums(counts, windows);
    counts.set("unit", counts.get("unit")! + 1);
    checkMinimums(counts, windows);
    counts.set("unit", counts.get("unit")! - 2);
    expect(() => checkMinimums(counts, windows)).toThrow(/unit/);
  }
});

for (const labels of [[], ["other"], ["unit", "boundary"]]) {
  test(`reject invalid layer assignment ${labels}`, () => {
    const properties = [{ name: "LABELS", value: labels }];
    expect(() => inventory([{ ...sample, properties }])).toThrow(/one test layer/);
  });
}

test("reject missing test binaries and preserve unrelated labels", () => {
  expect(() => inventory([{ ...sample, command: [] }])).toThrow(/unbuilt/);
  const properties = [{ name: "LABELS", value: ["cli_unit", "windows"] }];
  expect(inventory([{ ...sample, properties }]).get("cli_unit")).toBe(1);
});

test("invalid platform offsets cannot silently relax a floor", () => {
  const counts = new Map(Object.entries(baseline.minimum));
  for (const unit of [-1, 0.5]) {
    const non_windows_extra = { ...baseline.non_windows_extra, unit };
    expect(() => checkMinimums(counts, true, { ...baseline, non_windows_extra })).toThrow();
  }
});
