import fs from "node:fs";
import path from "node:path";
import os from "node:os";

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

function traceRoot(): string {
  const override = process.env.GDA_HOME ?? process.env.GDA_USERDATA;
  if (override !== undefined && override.trim() !== "") return path.resolve(override);
  if (process.platform === "win32") return path.join(process.env.APPDATA ?? os.homedir(), "game-develop-autopilot");
  if (process.platform === "darwin") {
    return path.join(os.homedir(), "Library", "Application Support", "game-develop-autopilot");
  }
  return path.join(process.env.XDG_DATA_HOME ?? path.join(os.homedir(), ".local", "share"), "game-develop-autopilot");
}

function readTraceDirectory(directory: string, records: TraceRecord[]): void {
  let entries: import("node:fs").Dirent[] = [];
  try {
    entries = fs.readdirSync(directory, { withFileTypes: true });
  } catch {
    return;
  }
  for (const entry of entries) {
    if (!entry.isFile() || !entry.name.startsWith("trace-") || !entry.name.endsWith(".jsonl")) continue;
    let text = "";
    try {
      text = fs.readFileSync(path.join(directory, entry.name), "utf8");
    } catch {
      continue;
    }
    for (const line of text.split(/\r?\n/)) {
      if (!line.trim()) continue;
      const record = parseObject(line);
      if (record) records.push(record);
    }
  }
}

function readTraceRecords(): TraceRecord[] {
  const records: TraceRecord[] = [];
  readTraceDirectory(path.join(traceRoot(), "cli-traces"), records);
  const projectsRoot = path.join(traceRoot(), "projects");
  let projects: import("node:fs").Dirent[] = [];
  try {
    projects = fs.readdirSync(projectsRoot, { withFileTypes: true });
  } catch {
    projects = [];
  }
  for (const project of projects) {
    if (!project.isDirectory()) continue;
    readTraceDirectory(path.join(projectsRoot, project.name, "traces"), records);
  }
  records.sort((left, right) => {
    const wall = numberField(left, "wall_end_ms") - numberField(right, "wall_end_ms");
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
  kind: "tool_call";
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
  return [
    ["bun", "run", "gda-dev-tools", "build"],
    ["bun", "run", "gda-dev-tools", "deploy", "--project", project],
    ["gda", "commands", "--format", "json"],
    ["gda", "driver", "status", "--project", project],
    ["gda", "get", "--scene", "Level/Player", "--property", "position", "--project", project],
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
    if (record.kind !== "tool_call") continue;
    const wall_end_ms = numberField(record, "wall_end_ms");
    if (startedAtMs !== undefined && wall_end_ms < startedAtMs) continue;
    const attrs = typeof record.attrs === "string" ? parseObject(record.attrs) : record.attrs;
    const fields = attrs && typeof attrs === "object" ? attrs as TraceRecord : record;
    const sent = record.request_sent ?? fields.request_sent;
    scoped.push({
      ...dimensions(fields),
      kind: "tool_call",
      ok: typeof record.ok === "boolean" ? record.ok : null,
      request_sent: typeof sent === "boolean" ? sent : undefined,
      wall_end_ms,
    });
  }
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
  const timestamp = new Date(
    Number(match[1]),
    Number(match[2]) - 1,
    Number(match[3]),
    Number(match[4]),
    Number(match[5]),
    Number(match[6] ?? 0),
    0,
  ).getTime();
  return Number.isFinite(timestamp) ? timestamp : undefined;
}

export function countEvidenceRows(text: string): number {
  const lines = text.split(/\r?\n/);
  const tableRows = lines.filter((line) => {
    const trimmed = line.trim();
    return trimmed.startsWith("|") && trimmed.endsWith("|") && !/^\|[\s:\-|]+\|$/.test(trimmed);
  });
  if (tableRows.length > 1) return tableRows.length - 1;
  return lines.filter((line) => /img\/|trace-|截图|evidence/i.test(line)).length;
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
    records = readRoundCoverageRecords(deps.cliRecords ?? readTraceRecords(), roundStartMs);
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
