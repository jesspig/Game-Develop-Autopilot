import fs from "node:fs";
import path from "node:path";

import { PROJECT_ROOT } from "../lib/config";

export type TraceRecord = Record<string, unknown>;

function stringField(record: TraceRecord, key: string): string {
  const value = record[key];
  return typeof value === "string" ? value : "";
}

function numberField(record: TraceRecord, key: string): number {
  const value = record[key];
  return typeof value === "number" && Number.isFinite(value) ? value : 0;
}

function eventWallMs(record: TraceRecord): number {
  const wall = numberField(record, "wall_end_ms");
  return wall !== 0 ? wall : numberField(record, "ts_ms");
}

export function readTraceRecords(projectRoot: string = process.cwd()): TraceRecord[] {
  const records: TraceRecord[] = [];
  const runsRoot = path.join(projectRoot, ".gda", "logs", "cli", "operations", "runs");
  let runs: import("node:fs").Dirent[] = [];
  try {
    runs = fs.readdirSync(runsRoot, { withFileTypes: true });
  } catch {
    return records;
  }
  for (const run of runs) {
    if (!run.isDirectory()) continue;
    const events = path.join(runsRoot, run.name, "events.jsonl");
    let text = "";
    try {
      text = fs.readFileSync(events, "utf8");
    } catch {
      continue;
    }
    for (const line of text.split(/\r?\n/)) {
      if (!line.trim()) continue;
      const record = parseObject(line);
      if (record) records.push(record);
    }
  }
  records.sort((left, right) => {
    const wall = eventWallMs(left) - eventWallMs(right);
    if (wall !== 0) return wall;
    return numberField(left, "seq") - numberField(right, "seq");
  });
  return records;
}

export type HarnessSetupOptions = {
  project: string;
};

export type HarnessCoverageOptions = {
  round: string;
  trace: string | null;
  json: boolean;
};

export type HarnessDigestOptions = {
  round: string;
  json: boolean;
};

export type StepRunner = (command: string[]) => number;

type Dimensions = {
  verb: string;
  locator: string;
  capability: string;
  safety: string;
  chain: string[];
  headless: boolean | null;
};

export type CoverageTraceRecord = Dimensions & {
  kind: "tool_call" | "cli.operation";
  run_id?: string;
  ok: boolean | null;
  request_sent?: boolean;
  wall_end_ms: number;
};

const outcomes = ["succeeded", "failed", "not_sent", "unknown"] as const;
type Counts = Record<(typeof outcomes)[number], number>;
type Cell = Dimensions & Counts;

type CoverageSummary = Counts & {
  schema: 2;
  matrix: Cell[];
  evidence_rows: number;
  suspected_gaming: boolean;
};

export type CoverageResult = CoverageSummary & {
  round_start_ms: number;
  trace_snapshot: string;
};

export type CausalTriple = {
  action: string;
  condition: string;
  consequence: string;
};

export type DigestResult = CoverageSummary & {
  round: string;
  q_items: string[];
  s_items: string[];
  levels: string[];
  playtime_minutes: number;
  causal_triples: CausalTriple[];
  coverage_gaps: Cell[];
};

const SNAPSHOT_NAME = "trace-snapshot.jsonl";

function message(error: unknown): string {
  return error instanceof Error ? error.message : String(error);
}

function defaultStepRunner(command: string[]): number {
  try {
    const result = Bun.spawnSync(command, {
      cwd: PROJECT_ROOT,
      stdin: "inherit",
      stdout: "inherit",
      stderr: "inherit",
    });
    return result.exitCode ?? 1;
  } catch (error) {
    console.error(`[ERROR] failed to start ${command[0]}: ${message(error)}`);
    return 1;
  }
}

export function setupCommandSequence(project: string): string[][] {
  const projectDir = path.resolve(project);
  const cli = path.join(projectDir, ".gda", "bin", process.platform === "win32" ? "gda.exe" : "gda");
  return [
    ["bun", "run", "gda-dev-tools", "build"],
    ["bun", "run", "gda-dev-tools", "deploy", "--project", projectDir],
    [cli, "--help"],
    [cli, "discover", "--instances"],
    [cli, "discover", "--format", "json"],
  ];
}

export async function runHarnessSetup(
  options: HarnessSetupOptions,
  runner: StepRunner = defaultStepRunner,
): Promise<number> {
  const steps = setupCommandSequence(options.project);
  for (const command of steps) {
    console.log(`\n$ ${command.join(" ")}`);
    const code = runner(command);
    console.log(`[SETUP] exit=${code} ${command.join(" ")}`);
    if (code !== 0) {
      console.error(`[ERROR] harness setup stopped at: ${command.join(" ")} (exit ${code})`);
      return code;
    }
  }
  console.log("\n[DONE] harness setup complete.");
  return 0;
}

function parseObject(text: string): TraceRecord | undefined {
  try {
    const value: unknown = JSON.parse(text);
    if (value && typeof value === "object" && !Array.isArray(value)) return value as TraceRecord;
  } catch {
    return undefined;
  }
}

function parseStringArray(value: unknown): string[] {
  let parsed: unknown = value;
  if (typeof parsed === "string") {
    try {
      parsed = JSON.parse(parsed);
    } catch {
      return [];
    }
  }
  if (!Array.isArray(parsed)) return [];
  return parsed.filter((item): item is string => typeof item === "string");
}

function cliData(record: TraceRecord): TraceRecord {
  const value = record.data;
  return value && typeof value === "object" && !Array.isArray(value) ? value as TraceRecord : {};
}

function cliString(data: TraceRecord, key: string): string {
  const value = data[key];
  if (typeof value === "string") return value;
  if (typeof value === "boolean") return value ? "true" : "false";
  return "";
}

function cliBoolean(data: TraceRecord, key: string): boolean | undefined {
  const value = data[key];
  if (typeof value === "boolean") return value;
  if (value === "true") return true;
  if (value === "false") return false;
  return undefined;
}

const refFlags = new Set([
  "scene", "managed", "runtime", "singleton", "object-id", "resource", "group", "memory", "class",
]);
const memberFlags = new Set(["method", "property", "signal", "what"]);

function firstFlag(flags: string[], names: Set<string>): string {
  for (const flag of flags) {
    const name = flag.split("=")[0].replace(/^--/, "");
    if (names.has(name)) return name;
  }
  return "";
}

function isConfirmedFlag(flags: string[]): boolean {
  for (const flag of flags) {
    const [name, ...rest] = flag.split("=");
    if (name.replace(/^--/, "") !== "confirm") continue;
    const value = rest.join("=").toLowerCase();
    return value === "" || ["true", "yes", "1", "on"].includes(value);
  }
  return false;
}

function cliCoverageRecords(records: TraceRecord[], startedAtMs?: number): CoverageTraceRecord[] {
  const runs = new Map<string, TraceRecord[]>();
  records.forEach((record, index) => {
    if (record.kind !== "cli.operation" || typeof record.verb === "string") return;
    const key = stringField(record, "run_id") || "single-" + String(index);
    const group = runs.get(key);
    if (group) group.push(record);
    else runs.set(key, [record]);
  });
  const scoped: CoverageTraceRecord[] = [];
  for (const group of runs.values()) {
    const command = group.find((record) => record.type === "cli.command");
    if (!command) continue;
    const commandData = cliData(command);
    const flags = parseStringArray(commandData.flags);
    const chain = [...new Set(group
      .filter((record) => record.type === "target.resolved" || record.type === "target.failed")
      .map((record) => cliString(cliData(record), "chain"))
      .filter((value) => value !== ""))];
    const result = group.find((record) => record.type === "cli.result");
    const resultData = result ? cliData(result) : undefined;
    const exitCode = resultData ? Number(resultData.exit_code) : NaN;
    const resultOk = resultData && Number.isFinite(exitCode) ? exitCode === 0 : undefined;
    const base = {
      ...dimensions({ verb: cliString(commandData, "command") }),
      kind: "cli.operation" as const,
      run_id: stringField(command, "run_id"),
      locator: firstFlag(flags, refFlags),
      capability: firstFlag(flags, memberFlags),
      safety: isConfirmedFlag(flags) ? "confirmed" : "unconfirmed",
      chain,
    };
    const outcomes = group.filter((record) => record.type === "request.outcome");
    const candidates = outcomes.length > 0 ? outcomes : [result ?? command];
    for (const candidate of candidates) {
      const data = cliData(candidate);
      const wallEndMs = numberField(candidate, "ts_ms") || Math.max(0, ...group.map((record) => numberField(record, "ts_ms")));
      if (startedAtMs !== undefined && wallEndMs < startedAtMs) continue;
      let ok: boolean | null;
      let requestSent: boolean | undefined;
      if (outcomes.length > 0) {
        const outcome = cliString(data, "outcome");
        ok = outcome === "completed" ? true : outcome === "" ? resultOk ?? null : false;
        requestSent = cliBoolean(data, "request_sent");
      } else {
        ok = resultOk ?? null;
        requestSent = cliBoolean(resultData ?? {}, "request_sent");
        if (requestSent === undefined && !group.some((record) => record.type === "request.prepared")) requestSent = false;
      }
      scoped.push({ ...base, request_sent: requestSent, ok, wall_end_ms: wallEndMs });
    }
  }
  return scoped;
}

function dimensions(record: TraceRecord): Dimensions {
  const { chain, headless } = record;
  return {
    verb: stringField(record, "verb"),
    locator: stringField(record, "locator"),
    capability: stringField(record, "capability"),
    safety: stringField(record, "safety"),
    chain: Array.isArray(chain) && chain.every((item) => typeof item === "string" && item !== "") ? chain : [],
    headless: typeof headless === "boolean" ? headless : null,
  };
}

export function readRoundCoverageRecords(
  records: TraceRecord[],
  startedAtMs?: number,
): CoverageTraceRecord[] {
  const scoped: CoverageTraceRecord[] = [];
  for (const record of records) {
    if (record.kind === "cli.operation") {
      if (typeof record.verb !== "string") continue;
      const wall_end_ms = numberField(record, "wall_end_ms");
      if (startedAtMs !== undefined && wall_end_ms < startedAtMs) continue;
      scoped.push({
        ...dimensions(record),
        kind: "cli.operation",
        ...(typeof record.run_id === "string" ? { run_id: record.run_id } : {}),
        ok: typeof record.ok === "boolean" ? record.ok : null,
        request_sent: typeof record.request_sent === "boolean" ? record.request_sent : undefined,
        wall_end_ms,
      });
      continue;
    }
    if (record.kind !== "tool_call") continue;
    const wall_end_ms = numberField(record, "wall_end_ms");
    if (startedAtMs !== undefined && wall_end_ms < startedAtMs) continue;
    const attrs = typeof record.attrs === "string" ? parseObject(record.attrs) : record.attrs;
    const fields = attrs && typeof attrs === "object" ? attrs as TraceRecord : record;
    const sent = record.request_sent ?? fields.request_sent;
    scoped.push({
      ...dimensions(fields),
      kind: "tool_call",
      ok: typeof record.ok === "boolean" ? record.ok : typeof fields.ok === "boolean" ? fields.ok : null,
      request_sent: typeof sent === "boolean" ? sent : undefined,
      wall_end_ms,
    });
  }
  scoped.push(...cliCoverageRecords(records, startedAtMs));
  scoped.sort((left, right) => left.wall_end_ms - right.wall_end_ms);
  return scoped;
}

export function parseTraceJsonl(text: string, startedAtMs?: number): CoverageTraceRecord[] {
  const records: TraceRecord[] = [];
  for (const line of text.split(/\r?\n/)) {
    if (!line.trim()) continue;
    const record = parseObject(line);
    if (record) records.push(record);
  }
  return readRoundCoverageRecords(records, startedAtMs);
}

export function parseRoundStartMs(roundName: string): number | undefined {
  const match = /^(\d{4})-(\d{2})-(\d{2})[_-](\d{2})-(\d{2})(?:-(\d{2}))?$/.exec(roundName);
  if (match === null) return undefined;
  const timestamp = Date.UTC(
    Number(match[1]),
    Number(match[2]) - 1,
    Number(match[3]),
    Number(match[4]),
    Number(match[5]),
    Number(match[6] ?? 0),
    0,
  );
  return Number.isFinite(timestamp) ? timestamp : undefined;
}

export function countEvidenceRows(text: string): number {
  const lines = text.split(/\r?\n/);
  const indicator = /img\/|trace-|截图|evidence|screenshot|\.png\b|\.jpe?g\b|\.webp\b|\.jsonl\b/i;
  const tableRows = lines.filter((line) => {
    const trimmed = line.trim();
    return trimmed.startsWith("|") && trimmed.endsWith("|") && !/^\|[\s:\-|]+\|$/.test(trimmed);
  });
  const tableSet = new Set(tableRows);
  const tableEvidence = tableRows.slice(1).filter((line) => indicator.test(line)).length;
  const proseEvidence = lines.filter((line) => !tableSet.has(line) && indicator.test(line)).length;
  return tableEvidence + proseEvidence;
}

function emptyCounts(): Counts {
  return { succeeded: 0, failed: 0, not_sent: 0, unknown: 0 };
}

export function computeCoverage(
  records: CoverageTraceRecord[],
  evidenceRows: number,
  roundStartMs?: number,
): CoverageResult {
  const counts = emptyCounts();
  const cells = new Map<string, Cell>();
  let first = 0;
  for (const record of records) {
    if (record.wall_end_ms > 0 && (!first || record.wall_end_ms < first)) first = record.wall_end_ms;
    const outcome = record.request_sent === false ? "not_sent"
      : record.ok === true ? "succeeded" : record.ok === false ? "failed" : "unknown";
    counts[outcome]++;
    if (!record.verb) continue;
    const axes = dimensions(record);
    const key = JSON.stringify(axes);
    const cell = cells.get(key) ?? { ...axes, ...emptyCounts() };
    cell[outcome]++;
    cells.set(key, cell);
  }
  return {
    schema: 2,
    ...counts,
    matrix: [...cells.values()],
    round_start_ms: roundStartMs ?? first,
    trace_snapshot: SNAPSHOT_NAME,
    evidence_rows: evidenceRows,
    suspected_gaming: counts.succeeded > 0 && evidenceRows === 0,
  };
}

export type CoverageDeps = {
  cliRecords?: TraceRecord[];
  projectRoot?: string;
};

export function runHarnessCoverage(
  options: HarnessCoverageOptions,
  deps: CoverageDeps = {},
): number {
  const roundDir = path.resolve(options.round);
  const roundStartMs = parseRoundStartMs(path.basename(roundDir));
  let records: CoverageTraceRecord[];
  if (options.trace !== null) {
    try {
      records = parseTraceJsonl(fs.readFileSync(path.resolve(options.trace), "utf8"), roundStartMs);
    } catch (error) {
      console.error(`[ERROR] cannot read trace file ${options.trace}: ${message(error)}`);
      return 1;
    }
  } else {
    records = readRoundCoverageRecords(
      deps.cliRecords ?? readTraceRecords(deps.projectRoot ?? process.cwd()),
      roundStartMs,
    );
  }
  const traceText = records.map((record) => JSON.stringify(record) + "\n").join("");
  const evidencePath = path.join(roundDir, "evidence.md");
  const evidenceRows = fs.existsSync(evidencePath)
    ? countEvidenceRows(fs.readFileSync(evidencePath, "utf8"))
    : 0;
  const result = computeCoverage(records, evidenceRows, roundStartMs);
  fs.mkdirSync(roundDir, { recursive: true });
  fs.writeFileSync(path.join(roundDir, result.trace_snapshot), traceText, "utf8");
  fs.writeFileSync(path.join(roundDir, "coverage.json"), `${JSON.stringify(result, null, 2)}\n`, "utf8");
  if (options.json) process.stdout.write(`${JSON.stringify(result, null, 2)}\n`);
  else process.stdout.write(`[COVERAGE] ${outcomes.map((key) => `${key}=${result[key]}`).join(" ")}\n`);
  return 0;
}

export function extractIds(text: string, prefix: "Q" | "S"): string[] {
  const found = new Set<string>();
  const expression = new RegExp(`\\b${prefix}(\\d+)\\b`, "g");
  for (const match of text.matchAll(expression)) found.add(`${prefix}${match[1]}`);
  return [...found].sort((a, b) => Number(a.slice(1)) - Number(b.slice(1)));
}

export function extractLevels(text: string): string[] {
  const countMatch = text.match(/(?:关卡数|关数|功能单元数|levels)\s*[:：=]?\s*(\d+)/i);
  if (countMatch) {
    const count = Number(countMatch[1]);
    if (Number.isFinite(count) && count > 0) {
      return Array.from({ length: Math.min(count, 100) }, (_, index) => `关卡${index + 1}`);
    }
  }
  const items: string[] = [];
  let inSection = false;
  for (const raw of text.split(/\r?\n/)) {
    const line = raw.trim();
    if (/^#{1,6}\s/.test(line)) {
      if (/关卡|level/i.test(line)) {
        inSection = true;
        continue;
      }
      if (inSection) break;
      continue;
    }
    if (!inSection) continue;
    const listItem = line.match(/^[-*+]\s+(.+)$/);
    if (listItem) {
      items.push(listItem[1].trim());
      continue;
    }
    const tableItem = line.match(/^\|\s*([^|]+?)\s*\|/);
    if (tableItem && !/^[\s:\-|]+$/.test(tableItem[1])) items.push(tableItem[1].trim());
  }
  return [...new Set(items)];
}

export function extractPlaytimeMinutes(text: string): number {
  const patterns = [
    /游玩时长\s*[:：]?\s*(\d+(?:\.\d+)?)\s*分钟/,
    /playtime_minutes\s*[:：]?\s*(\d+(?:\.\d+)?)/i,
    /单关[^\n]*?(\d+(?:\.\d+)?)\s*分钟/,
    /通关时长\s*[:：]?\s*(\d+(?:\.\d+)?)\s*分钟/,
    /完整通关[^\n]*?(\d+(?:\.\d+)?)\s*分钟/,
  ];
  for (const pattern of patterns) {
    const match = text.match(pattern);
    if (match) {
      const value = Number(match[1]);
      if (Number.isFinite(value)) return value;
    }
  }
  return 0;
}

export function extractCausalTriples(text: string): CausalTriple[] {
  const triples: CausalTriple[] = [];
  const seen = new Set<string>();
  for (const raw of text.split(/\r?\n/)) {
    const line = raw.trim();
    if (!line.includes("→") && !line.includes("->")) continue;
    const segments = line.includes("|") ? line.split("|") : [line];
    for (const segment of segments) {
      const parts = segment
        .split(/→|->/)
        .map((part) => part.trim())
        .filter((part) => part.length > 0);
      if (parts.length < 3) continue;
      const triple: CausalTriple = {
        action: parts[0],
        condition: parts[1],
        consequence: parts.slice(2).join(" → "),
      };
      const key = `${triple.action}\u0000${triple.condition}\u0000${triple.consequence}`;
      if (seen.has(key)) continue;
      seen.add(key);
      triples.push(triple);
    }
  }
  return triples;
}

function validCounts(value: TraceRecord): value is TraceRecord & Counts {
  return outcomes.every((key) => Number.isSafeInteger(value[key]) && Number(value[key]) >= 0);
}

export function buildDigest(
  round: string,
  reportText: string,
  evidenceText: string,
  coverageText: string,
): DigestResult {
  if (reportText.trim() === "") throw new Error("report.md is empty");
  if (!/^#{1,6}\s/m.test(reportText) && extractIds(reportText, "Q").length === 0) {
    throw new Error("report.md has no recognizable structure");
  }
  if (evidenceText.trim() === "") throw new Error("evidence.md is empty");
  let coverage: Record<string, unknown>;
  try {
    coverage = JSON.parse(coverageText) as Record<string, unknown>;
  } catch {
    throw new Error("coverage.json is not valid JSON");
  }
  if (coverage?.schema !== 2 || !Array.isArray(coverage.matrix) || !validCounts(coverage) ||
      !coverage.matrix.every((cell) => cell && typeof cell.verb === "string" && cell.verb && validCounts(cell))) {
    throw new Error("coverage.json requires schema 2 with outcome counts and matrix");
  }
  const matrix: Cell[] = coverage.matrix;
  const evidenceRows = countEvidenceRows(evidenceText);
  const combined = `${reportText}\n${evidenceText}`;
  return {
    schema: 2,
    round,
    q_items: extractIds(reportText, "Q"),
    s_items: extractIds(reportText, "S"),
    levels: extractLevels(combined),
    playtime_minutes: extractPlaytimeMinutes(combined),
    causal_triples: extractCausalTriples(combined),
    matrix,
    coverage_gaps: matrix.filter((cell) => !cell.succeeded),
    succeeded: coverage.succeeded,
    failed: coverage.failed,
    not_sent: coverage.not_sent,
    unknown: coverage.unknown,
    evidence_rows: evidenceRows,
    suspected_gaming: coverage.succeeded > 0 && evidenceRows === 0,
  };
}

export function runHarnessDigest(options: HarnessDigestOptions): number {
  const roundDir = path.resolve(options.round);
  const reportPath = path.join(roundDir, "report.md");
  const evidencePath = path.join(roundDir, "evidence.md");
  const coveragePath = path.join(roundDir, "coverage.json");
  for (const input of [reportPath, evidencePath, coveragePath]) {
    if (!fs.existsSync(input)) {
      console.error(`[ERROR] missing digest input: ${input}`);
      return 1;
    }
  }
  let digest: DigestResult;
  try {
    digest = buildDigest(
      path.basename(roundDir),
      fs.readFileSync(reportPath, "utf8"),
      fs.readFileSync(evidencePath, "utf8"),
      fs.readFileSync(coveragePath, "utf8"),
    );
  } catch (error) {
    console.error(`[ERROR] digest parse failed: ${message(error)}`);
    return 1;
  }
  fs.writeFileSync(path.join(roundDir, "digest.json"), `${JSON.stringify(digest, null, 2)}\n`, "utf8");
  if (options.json) process.stdout.write(`${JSON.stringify(digest, null, 2)}\n`);
  else process.stdout.write(
    `[DIGEST] ${digest.round} q=${digest.q_items.length} s=${digest.s_items.length} levels=${digest.levels.length} gaps=${digest.coverage_gaps.length}\n`,
  );
  return 0;
}
