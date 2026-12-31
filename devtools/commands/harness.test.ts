import fs from "node:fs";
import path from "node:path";

import { describe, expect, spyOn, test } from "bun:test";

import { PROJECT_ROOT } from "../lib/config";
import {
  buildDigest,
  computeCoverage,
  countEvidenceRows,
  parseRoundStartMs,
  parseTraceJsonl,
  readRoundCoverageRecords,
  readTraceRecords,
  runHarnessCoverage,
  runHarnessSetup,
  setupCommandSequence,
} from "./harness";

const axes = {
  verb: "get", locator: "scene", capability: "property", safety: "read",
  chain: ["set", "get"], headless: true,
};
const event = { kind: "tool_call", source: "plugin", ok: true, attrs: JSON.stringify(axes) };
const evidence = "| case | evidence |\n| --- | --- |\n| U1 | img/u1.png |";

function cliLine(runId: string, seq: number, tsMs: number, type: string, data: Record<string, unknown>) {
  return JSON.stringify({
    schema_version: 1, kind: "cli.operation", seq, ts_ms: tsMs, ts: new Date(tsMs).toISOString(),
    run_id: runId, side: "cli", severity: "info", type, message: type, data,
  });
}

function writeCliRun(projectRoot: string, runId: string, lines: string[]) {
  const run = path.join(projectRoot, ".gda", "logs", "cli", "operations", "runs", runId);
  fs.mkdirSync(run, { recursive: true });
  fs.writeFileSync(path.join(run, "events.jsonl"), lines.join("\n") + "\n", "utf8");
}

function cliCommandEvent(command: string, flags: string[], argv: string[]) {
  return { argv: JSON.stringify(argv), flags: JSON.stringify(flags), command };
}

describe("harness composition coverage", () => {
  test("counts outcomes once, with no credit for unsent or unknown calls", () => {
    const records = readRoundCoverageRecords([
      event, { ...event, ok: false }, { ...event, ok: "true" },
      { ...event, source: "cli", request_sent: false },
      { ...event, attrs: { ...axes, request_sent: false }, ok: false },
      { ...event, kind: "lifecycle" }, { ...event, kind: "snapshot" },
    ]);
    const result = computeCoverage(records, 0);
    const counts = { succeeded: 1, failed: 1, unknown: 1, not_sent: 2 };
    expect(result).toMatchObject({ ...counts, schema: 2, suspected_gaming: true });
    expect(result.matrix).toEqual([{ ...axes, ...counts }]);
  });

  test("each dimension distinguishes observed cells and preserves chain order", () => {
    const variants = [
      {}, { verb: "inspect" }, { locator: "resource" }, { capability: "method" },
      { safety: "confirmed" }, { chain: ["get", "set"] }, { headless: false },
    ];
    const rows = variants.map((variant) => ({ ...event, attrs: { ...axes, ...variant } }));
    const coverage = computeCoverage(readRoundCoverageRecords(rows), 1);
    expect(coverage.matrix).toEqual(variants.map((variant) => ({
      ...axes, ...variant, succeeded: 1, failed: 0, unknown: 0, not_sent: 0,
    })));
  });

  test("invalid JSON and missing dimensions cannot invent a chain or verb", () => {
    const records = parseTraceJsonl([
      "{", "null", "[]", JSON.stringify({ ...event, attrs: "{", tool: "legacy", ok: false }),
      JSON.stringify({ ...event, attrs: { verb: "get", chain: ["get", 1] } }),
    ].join("\n"));
    const coverage = computeCoverage(records, 1);
    expect(coverage.failed).toBe(1);
    expect(coverage.matrix).toHaveLength(1);
    expect(coverage.matrix[0]).toMatchObject({ verb: "get", chain: [], headless: null });
    expect(JSON.stringify(records)).not.toContain("legacy");
  });

  test("digest reports only observed cells without success as gaps", () => {
    const denied = { ...axes, safety: "confirmation" };
    const records = readRoundCoverageRecords([
      { ...event, ok: false }, event, { ...event, attrs: denied, ok: false },
    ]);
    const result = computeCoverage(records, 0);
    const digest = buildDigest("round", "# Q1", evidence, JSON.stringify(result));
    expect(digest).toMatchObject({ succeeded: 1, failed: 2, evidence_rows: 1, suspected_gaming: false });
    expect(digest.coverage_gaps).toEqual([{ ...denied, succeeded: 0, failed: 1, unknown: 0, not_sent: 0 }]);
    expect(() => buildDigest("round", "# Q1", evidence, '{"schema":1}')).toThrow("schema 2");
  });

  test("discovery and explicit replay use the same round and sanitized snapshot", () => {
    const container = path.join(PROJECT_ROOT, ".handoff");
    fs.mkdirSync(container, { recursive: true });
    const ignore = path.join(container, ".gitignore");
    if (!fs.existsSync(ignore)) fs.writeFileSync(ignore, "*\n", { flag: "wx" });
    expect(fs.readFileSync(ignore, "utf8").trim()).toBe("*");
    const root = fs.mkdtempSync(path.join(container, "harness-"));
    const round = path.join(root, "2026-12-10_22-37-15");
    const start = Date.UTC(2026, 11, 10, 22, 37, 15);
    const output: string[] = [];
    const spy = spyOn(process.stdout, "write").mockImplementation((chunk: unknown) => {
      output.push(String(chunk));
      return true;
    });
    try {
      expect(parseRoundStartMs("2026-12-10-22-37")).toBe(start - 15000);
      const cliRecords = [
        event, { ...event, wall_end_ms: start - 1 },
        { ...event, wall_end_ms: start, args_digest: "private" },
        { ...event, wall_end_ms: start + 1, ok: false },
      ];
      expect(runHarnessCoverage({ round, trace: null, json: true }, { cliRecords })).toBe(0);
      const result = JSON.parse(output.join(""));
      expect(result).toMatchObject({ succeeded: 1, failed: 1, round_start_ms: start });
      const trace = path.join(round, result.trace_snapshot);
      const snapshot = fs.readFileSync(trace, "utf8");
      expect(snapshot).not.toContain("private");
      expect(parseTraceJsonl(snapshot)).toHaveLength(2);
      output.length = 0;
      expect(runHarnessCoverage({ round: path.join(root, "replay", path.basename(round)), trace, json: true })).toBe(0);
      expect(JSON.parse(output.join(""))).toEqual(result);
    } finally {
      spy.mockRestore();
      fs.rmSync(root, { recursive: true, force: true });
    }
  });

  test("default coverage consumes the real CLI event schema", () => {
    const container = path.join(PROJECT_ROOT, ".handoff");
    fs.mkdirSync(container, { recursive: true });
    const ignore = path.join(container, ".gitignore");
    if (!fs.existsSync(ignore)) fs.writeFileSync(ignore, "*\n", { flag: "wx" });
    const root = fs.mkdtempSync(path.join(container, "harness-cli-"));
    const projectRoot = path.join(root, "project");
    const round = path.join(root, "round", "2026-12-10_22-37-15");
    const start = Date.UTC(2026, 11, 10, 22, 37, 15);
    const secret = "DoNotLeakThisValue";
    try {
      writeCliRun(projectRoot, "run-ok", [
        cliLine("run-ok", 1, start + 10, "cli.command",
          cliCommandEvent("set", ["--scene", "--property", "--value", "--confirm"],
            [".", "api_token", "[redacted]", "--confirm", secret])),
        cliLine("run-ok", 2, start + 20, "target.resolved",
          { target_project: "C:/owner", instance_id: "inst-1", chain: "plugin-index" }),
        cliLine("run-ok", 3, start + 30, "request.prepared",
          { request_id: "r-1", method: "set_property", timeout_ms: "30000" }),
        cliLine("run-ok", 4, start + 40, "request.outcome",
          { outcome: "completed", request_sent: "true", message: "ok" }),
        cliLine("run-ok", 5, start + 41, "cli.result", { exit_code: "0", duration_ms: "31" }),
      ]);
      writeCliRun(projectRoot, "run-fail", [
        cliLine("run-fail", 1, start + 50, "cli.command",
          cliCommandEvent("set", ["--scene", "--property", "--value", "--confirm"],
            [".", "api_token", "[redacted]", "--confirm"])),
        cliLine("run-fail", 2, start + 60, "request.outcome",
          { outcome: "timeout", request_sent: "false", message: "timed out" }),
      ]);
      writeCliRun(projectRoot, "run-unknown", [
        cliLine("run-unknown", 1, start + 90, "cli.command",
          cliCommandEvent("get", ["--resource"], ["res://a.tres"])),
        cliLine("run-unknown", 2, start + 91, "cli.result", { exit_code: "2", duration_ms: "1" }),
      ]);
      const output: string[] = [];
      const spy = spyOn(process.stdout, "write").mockImplementation((chunk: unknown) => {
        output.push(String(chunk));
        return true;
      });
      try {
        expect(runHarnessCoverage({ round, trace: null, json: true }, { projectRoot })).toBe(0);
      } finally {
        spy.mockRestore();
      }
      const result = JSON.parse(output.join(""));
      expect(result).toMatchObject({ succeeded: 1, failed: 0, not_sent: 2, unknown: 0, round_start_ms: start });
      expect(result.matrix).toEqual([
        { verb: "set", locator: "scene", capability: "property", safety: "confirmed",
          chain: ["plugin-index"], headless: null, succeeded: 1, failed: 0, unknown: 0, not_sent: 0 },
        { verb: "set", locator: "scene", capability: "property", safety: "confirmed",
          chain: [], headless: null, succeeded: 0, failed: 0, unknown: 0, not_sent: 1 },
        { verb: "get", locator: "resource", capability: "", safety: "unconfirmed",
          chain: [], headless: null, succeeded: 0, failed: 0, unknown: 0, not_sent: 1 },
      ]);
      const snapshot = fs.readFileSync(path.join(round, result.trace_snapshot), "utf8");
      expect(snapshot).not.toContain(secret);
      expect(parseTraceJsonl(snapshot)).toHaveLength(3);
      output.length = 0;
      const replay = spyOn(process.stdout, "write").mockImplementation((chunk: unknown) => {
        output.push(String(chunk));
        return true;
      });
      try {
        expect(runHarnessCoverage({
          round: path.join(root, "replay", path.basename(round)),
          trace: path.join(round, result.trace_snapshot), json: true,
        })).toBe(0);
      } finally {
        replay.mockRestore();
      }
      expect(JSON.parse(output.join(""))).toEqual(result);
    } finally {
      fs.rmSync(root, { recursive: true, force: true });
    }
  });

  test("explicit trace still accepts legacy tool_call records", () => {
    const container = path.join(PROJECT_ROOT, ".handoff");
    fs.mkdirSync(container, { recursive: true });
    const root = fs.mkdtempSync(path.join(container, "harness-trace-"));
    try {
      const trace = path.join(root, "trace.jsonl");
      fs.writeFileSync(trace, [
        JSON.stringify({ kind: "tool_call", ok: true, wall_end_ms: 100, attrs: JSON.stringify(axes), source: "cli" }),
        JSON.stringify({ kind: "lifecycle", ok: false, wall_end_ms: 200 }),
      ].join("\n") + "\n", "utf8");
      const output: string[] = [];
      const spy = spyOn(process.stdout, "write").mockImplementation((chunk: unknown) => {
        output.push(String(chunk));
        return true;
      });
      try {
        expect(runHarnessCoverage({ round: path.join(root, "round"), trace, json: true })).toBe(0);
      } finally {
        spy.mockRestore();
      }
      expect(JSON.parse(output.join(""))).toMatchObject({ succeeded: 1, failed: 0, unknown: 0 });
    } finally {
      fs.rmSync(root, { recursive: true, force: true });
    }
  });

  test("cli runs derive per-request outcomes and normalize --confirm=true/false", () => {
    const container = path.join(PROJECT_ROOT, ".handoff");
    fs.mkdirSync(container, { recursive: true });
    const root = fs.mkdtempSync(path.join(container, "harness-cli-outcomes-"));
    const projectRoot = path.join(root, "project");
    const start = Date.UTC(2026, 12, 10, 22, 37, 15);
    try {
      writeCliRun(projectRoot, "run-batch", [
        cliLine("run-batch", 1, start + 10, "cli.command",
          cliCommandEvent("set", ["--scene", "--property", "--confirm=true"], [])),
        cliLine("run-batch", 2, start + 20, "request.outcome",
          { outcome: "completed", request_sent: "true" }),
        cliLine("run-batch", 3, start + 30, "request.outcome",
          { outcome: "timeout", request_sent: "true" }),
        cliLine("run-batch", 4, start + 40, "cli.result", { exit_code: "1" }),
      ]);
      writeCliRun(projectRoot, "run-rejected", [
        cliLine("run-rejected", 1, start + 50, "cli.command",
          cliCommandEvent("set", ["--scene", "--property", "--confirm=false"], [])),
        cliLine("run-rejected", 2, start + 60, "request.prepared", { request_id: "r-1" }),
        cliLine("run-rejected", 3, start + 70, "cli.result", { exit_code: "3" }),
      ]);
      writeCliRun(projectRoot, "run-precheck", [
        cliLine("run-precheck", 1, start + 80, "cli.command",
          cliCommandEvent("get", ["--resource"], [])),
        cliLine("run-precheck", 2, start + 90, "cli.result", { exit_code: "2" }),
      ]);
      const records = readTraceRecords(projectRoot);
      expect(records).toHaveLength(9);
      const coverage = readRoundCoverageRecords(records, start);
      expect(coverage).toHaveLength(4);
      expect(coverage.map((record) => ({ ok: record.ok, sent: record.request_sent, safety: record.safety }))).toEqual([
        { ok: true, sent: true, safety: "confirmed" },
        { ok: false, sent: true, safety: "confirmed" },
        { ok: false, sent: undefined, safety: "unconfirmed" },
        { ok: false, sent: false, safety: "unconfirmed" },
      ]);
      expect(computeCoverage(coverage, 1)).toMatchObject({ succeeded: 1, failed: 2, not_sent: 1, unknown: 0 });
    } finally {
      fs.rmSync(root, { recursive: true, force: true });
    }
  });

  test("legacy tool_call attrs.ok is honored and readTraceRecords orders by ts_ms fallback", () => {
    const records = readRoundCoverageRecords([
      { kind: "tool_call", attrs: { ...axes, ok: false }, wall_end_ms: 100 },
      { kind: "tool_call", ok: false, attrs: { ...axes, ok: true }, wall_end_ms: 101 },
    ]);
    expect(records.map((record) => record.ok)).toEqual([false, false]);
    const container = path.join(PROJECT_ROOT, ".handoff");
    fs.mkdirSync(container, { recursive: true });
    const root = fs.mkdtempSync(path.join(container, "harness-cli-order-"));
    const projectRoot = path.join(root, "project");
    const start = Date.UTC(2026, 12, 10, 22, 37, 15);
    try {
      writeCliRun(projectRoot, "run-late", [cliLine("run-late", 1, start + 200, "cli.command", cliCommandEvent("get", [], []))]);
      writeCliRun(projectRoot, "run-early", [cliLine("run-early", 2, start + 100, "cli.command", cliCommandEvent("set", [], []))]);
      const ordered = readTraceRecords(projectRoot);
      expect(ordered.map((record) => record.run_id)).toEqual(["run-early", "run-late"]);
    } finally {
      fs.rmSync(root, { recursive: true, force: true });
    }
  });

  test("evidence rows require evidence indicators rather than arbitrary tables", () => {
    const qTable = "| Q1 | S1 | 关卡1 |\n| --- | --- | --- |\n| Q2 | S2 | 关卡2 |";
    expect(countEvidenceRows(qTable)).toBe(0);
    expect(countEvidenceRows(evidence)).toBe(1);
    const digest = buildDigest("round", "# Q1", qTable, JSON.stringify(computeCoverage(readRoundCoverageRecords([event]), 0)));
    expect(digest).toMatchObject({ evidence_rows: 0, suspected_gaming: true });
  });
});

describe("harness setup command sequence", () => {
  const project = path.join(PROJECT_ROOT, "examples", "sample");
  const cli = path.join(project, ".gda", "bin", process.platform === "win32" ? "gda.exe" : "gda");

  test("uses the project-local CLI and current three-stage discovery surface", () => {
    const steps = setupCommandSequence(project);
    expect(steps).toEqual([
      ["bun", "run", "gda-dev-tools", "build"],
      ["bun", "run", "gda-dev-tools", "deploy", "--project", project],
      [cli, "--help"],
      [cli, "discover", "--instances"],
      [cli, "discover", "--format", "json"],
    ]);
    const cliSteps = steps.slice(2);
    expect(cliSteps.every((command) => command[0] === cli)).toBe(true);
    expect(cliSteps.some((command) => command.includes("--project"))).toBe(false);
  });

  test("runHarnessSetup stops on the first failing step", async () => {
    const steps = setupCommandSequence(project);
    const executed: string[][] = [];
    const code = await runHarnessSetup({ project }, (command) => {
      executed.push(command);
      return executed.length === 3 ? 2 : 0;
    });
    expect(code).toBe(2);
    expect(executed).toEqual(steps.slice(0, 3));
  });
});
