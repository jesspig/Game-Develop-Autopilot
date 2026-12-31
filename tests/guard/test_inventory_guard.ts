import { execFileSync } from "node:child_process";
import assert from "node:assert/strict";
import baseline from "../data/test_inventory_baseline.json";

type Entry = { name: string; command?: string[]; properties?: { name: string; value: unknown }[] };
const layers = ["guard", "unit", "boundary", "integration", "cli_unit", "cli_contract", "gcp_contract"];

export function inventory(tests: Entry[]) {
  const counts = new Map(layers.map(layer => [layer, 0]));
  const names = new Set<string>();
  for (const { name, command, properties } of tests) {
    if (!name || names.has(name)) throw new Error(`empty or duplicate test name: ${name}`);
    names.add(name);
    if (!command?.length || name.endsWith("_NOT_BUILT")) throw new Error(`unbuilt test: ${name}`);
    const labels = properties?.find(p => p.name === "LABELS")?.value;
    if (!Array.isArray(labels)) throw new Error(`missing labels: ${name}`);
    const assigned = labels.filter(label => counts.has(label));
    if (assigned.length !== 1) throw new Error(`expected one test layer: ${name} (${labels})`);
    const layer = assigned[0];
    counts.set(layer, counts.get(layer)! + 1);
  }
  return counts;
}

export function checkComposition(tests: Entry[]) {
  const names = new Set(tests.map(test => test.name));
  for (const name of [
    "CompositionDispatchTest.ExpiredPlanCannotRunOnLaterDrain",
    "CompositionDispatchTest.ExportStartingAfterSubmissionBlocksExecution",
    "CompositionConfirmationTest.EveryCatalogActionDeclaresItsOwnConfirmationGate",
    "CompositionConfirmationTest.ConfirmationGateRunsBeforeAnyStepExecutes",
    "ProgramRunnerTest.RunsCatalogStepsAndStopsAtFirstFailure",
    "ActionBindingTest.ValidatesMergedArgumentsAndTarget",
    "CompositionBoundaryTest.RedactionTraversesBatchResultsWithoutChangingPublicUtf8",
    "ProgramIntegrationTest.BatchResolvesMemoryHandlesAcrossStepsInOneFrame",
    "ProgramIntegrationTest.InvalidLaterStepPreventsEarlierExecution",
    "ComposedExecLiveTest.SingleAndBatchSendOneProgramWithOrderedPlans",
    "GameSessionDispatchFixture.RuntimeScriptRequiresConfirmationAndCollectsResponseOnce",
    "cli_entry_e2e",
  ]) assert(names.has(name), `missing composition regression: ${name}`);
}

export function checkMinimums(counts: Map<string, number>, windows: boolean, limits = baseline) {
  const extras: Record<string, number> = limits.non_windows_extra;
  const floors: Record<string, number> = limits.minimum;
  assert.deepEqual(Object.keys(floors).sort(), [...layers].sort());
  assert(Object.keys(extras).length && Object.keys(extras).every(key => layers.includes(key)));
  for (const layer of layers) {
    const extra = Object.hasOwn(extras, layer) ? extras[layer] : 0;
    assert(Number.isSafeInteger(extra) && extra >= 0 && Number.isSafeInteger(floors[layer]) && floors[layer] > 0);
    const minimum = floors[layer] + (windows ? 0 : extra);
    const actual = counts.get(layer) ?? 0;
    assert(actual >= minimum, `${layer}: found ${actual}, require at least ${minimum}`);
  }
}

if (import.meta.main) {
  const args = process.argv.slice(2);
  if (args.length === 1 && args[0] === "--self-test") {
    const sample = { name: "sample", command: ["test"], properties: [{ name: "LABELS", value: ["unit"] }] };
    assert.throws(() => checkComposition([sample]), /missing composition regression/);
    assert.equal(inventory([sample]).get("unit"), 1);
    assert.throws(() => inventory([sample, sample]), /duplicate/);
    assert.throws(() => inventory([{ ...sample, properties: [] }]), /missing labels/);
  } else {
    if (args.length && (args.length !== 2 || args[0] !== "--preset" || !args[1])) {
      throw new Error("usage: test_inventory_guard.ts [--preset name | --self-test]");
    }
    const output = execFileSync("ctest", [...args, "--show-only=json-v1"], { encoding: "utf8", maxBuffer: 64 << 20 });
    const tests = JSON.parse(output).tests;
    checkComposition(tests);
    const counts = inventory(tests);
    checkMinimums(counts, process.platform === "win32");
    console.log(Object.fromEntries(counts));
  }
}