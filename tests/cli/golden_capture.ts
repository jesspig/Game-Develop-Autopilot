import fs from "node:fs";
import path from "node:path";

import { createIsolation, runCase, type Runner } from "./golden_env";
import { NORMALIZATION_RULES, normalizeText } from "./golden_normalize";

const ROOT = process.cwd();
const DEFAULT_OUT = path.join(ROOT, "tests", "data", "cli_golden");
const DEFAULT_CLI = path.join(ROOT, "build", "debug", process.platform === "win32" ? "gda.exe" : "gda");
const DEFAULT_TIMEOUT_MS = 25000;

interface ComposedManifest {
  data: {
    surface: string;
    commands: string[];
    contract?: { groups: string[] };
  };
}

interface GoldenCase {
  id: string;
  kind: string;
  argv: string[];
}

interface GoldenRecord {
  id: string;
  kind: string;
  argv: string[];
  exit: number | null;
  stdout: string;
  stderr: string;
}

interface SkippedCase {
  id: string;
  reason: string;
}

export interface GoldenManifest {
  schema_version: number;
  generated_by: string;
  source_cli: string;
  cli_version: string;
  group_count: number;
  command_count: number;
  case_count: number;
  top_level_count: number;
  error_path_count: number;
  kinds: Record<string, number>;
  commands: string[];
  top_level: string[];
  unsafe_skipped: SkippedCase[];
  deferred: readonly { id: string; reason: string }[];
  normalization: readonly string[];
  env_keys: string[];
}

function parseArgs(argv: string[]): {
  out: string;
  cli: string;
  timeoutMs: number;
  filter: string | null;
} {
  let out = DEFAULT_OUT;
  let cli = DEFAULT_CLI;
  let timeoutMs = DEFAULT_TIMEOUT_MS;
  let filter: string | null = null;
  for (let index = 0; index < argv.length; index += 1) {
    const token = argv[index];
    const next = argv[index + 1];
    if (token === "--out" && next !== undefined) {
      out = path.resolve(next);
      index += 1;
    } else if (token === "--cli" && next !== undefined) {
      cli = path.resolve(next);
      index += 1;
    } else if (token === "--timeout-ms" && next !== undefined) {
      timeoutMs = Number(next);
      index += 1;
    } else if (token === "--filter" && next !== undefined) {
      filter = next;
      index += 1;
    } else {
      throw new Error("usage: golden_capture.ts [--out <dir>] [--cli <path>] [--timeout-ms <n>] [--filter <regex>]");
    }
  }
  return { out, cli, timeoutMs, filter };
}

function buildComposedCases(source: ComposedManifest): { cases: GoldenCase[]; topLevel: string[] } {
  const topLevel = [...new Set(source.data.commands.map(name => name.split(" ")[0]))];
  const cases: GoldenCase[] = [
    { id: "help.get.scene", kind: "flag.help", argv: ["get", "--scene", "--help"] },
    { id: "help.batch", kind: "flag.help", argv: ["--batch", "--help"] },
    { id: "help.binding", kind: "flag.help", argv: ["--as", "--help"] },
    { id: "err.retired-process", kind: "error.path", argv: ["call", "--process", "obsolete"] },
    { id: "root.version", kind: "root.version", argv: ["--version"] },
    { id: "root.help", kind: "root.help", argv: ["--help"] },
    { id: "root.commands-json", kind: "root.manifest", argv: ["commands", "--format", "json"] },
    { id: "driver.list", kind: "command.base", argv: ["driver", "list"] },
    { id: "driver.describe", kind: "command.base", argv: ["driver", "describe"] },
    { id: "driver.status", kind: "command.base", argv: ["driver", "status"] },
    { id: "get.scene", kind: "command.base", argv: ["get", "--scene", "Level/Player", "--property", "position"] },
    { id: "set.needs-confirm", kind: "command.base", argv: ["set", "--scene", "Level/Player", "--property", "visible", "--value", "false"] },
    { id: "set.confirmed", kind: "command.base", argv: ["set", "--scene", "Level/Player", "--property", "visible", "--value", "false", "--confirm"] },
    { id: "call.args", kind: "command.base", argv: ["call", "--scene", "Level/Player", "--method", "do_work", "--args", "[1,2]", "--confirm"] },
    { id: "variant.pretty.driver.status", kind: "variant.pretty", argv: ["driver", "status", "--pretty"] },
    { id: "help.task.get", kind: "flag.help", argv: ["task", "get", "--help"] },
    { id: "help.exec.runtime", kind: "flag.help", argv: ["exec", "--runtime", "--help"] },
    { id: "err.unknown-verb", kind: "error.path", argv: ["nosuchverb", "--scene", "X"] },
    { id: "err.missing-ref", kind: "error.path", argv: ["get"] },
    { id: "err.unknown-backend", kind: "error.path", argv: ["get", "--backend", "blender", "--scene", "X"] },
    { id: "err.unknown-dimension", kind: "error.path", argv: ["get", "--unknown-dimension", "x"] },
    { id: "err.unsupported-dimension", kind: "error.path", argv: ["get", "--class", "Node"] },
    { id: "err.bad-type-hint", kind: "error.path", argv: ["set", "--scene", "X", "--property", "p", "--value", "1", "--type-hint", "NoSuchType", "--confirm"] },
    { id: "err.unknown-flag", kind: "error.path", argv: ["get", "--scene", "X", "--nope"] },
  ];
  return { cases, topLevel };
}

function countKinds(records: GoldenRecord[]): Record<string, number> {
  const counts: Record<string, number> = {};
  for (const record of records) counts[record.kind] = (counts[record.kind] ?? 0) + 1;
  return counts;
}

function readCliVersion(runner: Runner, timeoutMs: number): string {
  const isolation = createIsolation("version");
  try {
    const result = runCase(runner, isolation, ["--version"], timeoutMs);
    const parsed = JSON.parse(result.stdout) as { data?: { version?: string } };
    return parsed.data?.version ?? "";
  } finally {
    isolation.cleanup();
  }
}

function readSourceManifest(runner: Runner, timeoutMs: number): ComposedManifest {
  const isolation = createIsolation("manifest");
  try {
    const result = runCase(runner, isolation, ["commands", "--format", "json"], timeoutMs);
    if (result.exit !== 0) {
      throw new Error("commands --format json failed with exit " + String(result.exit) + ": " + result.stderr.slice(0, 400));
    }
    return JSON.parse(result.stdout) as ComposedManifest;
  } finally {
    isolation.cleanup();
  }
}

function runAll(runner: Runner, cases: GoldenCase[], timeoutMs: number): { records: GoldenRecord[]; skipped: SkippedCase[] } {
  const isolation = createIsolation("capture");
  const records: GoldenRecord[] = [];
  const skipped: SkippedCase[] = [];
  try {
    for (const item of cases) {
      const result = runCase(runner, isolation, item.argv, timeoutMs);
      if (result.timedOut) {
        skipped.push({ id: item.id, reason: "超过 " + String(timeoutMs) + " ms 未结束，按不安全用例跳过" });
        process.stderr.write("[golden] timeout, skipped: " + item.id + "\n");
        continue;
      }
      records.push({
        id: item.id,
        kind: item.kind,
        argv: item.argv,
        exit: result.exit,
        stdout: normalizeText(result.stdout, isolation.root),
        stderr: normalizeText(result.stderr, isolation.root),
      });
    }
  } finally {
    isolation.cleanup();
  }
  return { records, skipped };
}

export function buildGolden(runner: Runner, out: string, timeoutMs: number, filter: string | null): GoldenManifest {
  const source = readSourceManifest(runner, timeoutMs);
  const built = buildComposedCases(source);
  const selected = filter === null ? built.cases : built.cases.filter((item) => new RegExp(filter).test(item.id));
  const executed = runAll(runner, selected, timeoutMs);
  const records = executed.records.sort((a, b) => a.id.localeCompare(b.id));
  const keyIsolation = createIsolation("keys");
  const envKeys = Object.keys(keyIsolation.env).sort();
  keyIsolation.cleanup();
  const manifest: GoldenManifest = {
    schema_version: 1,
    generated_by: "tests/cli/golden_capture.ts",
    source_cli: path.relative(ROOT, runner.command).split(path.sep).join("/"),
    cli_version: readCliVersion(runner, timeoutMs),
    group_count: source.data.contract?.groups?.length ?? 0,
    command_count: source.data.commands.length,
    case_count: records.length,
    top_level_count: built.topLevel.length,
    error_path_count: records.filter((record) => record.kind === "error.path").length,
    kinds: countKinds(records),
    commands: [...source.data.commands].sort(),
    top_level: built.topLevel,
    unsafe_skipped: executed.skipped,
    deferred: [],
    normalization: NORMALIZATION_RULES,
    env_keys: envKeys,
  };
  fs.mkdirSync(out, { recursive: true });
  fs.writeFileSync(path.join(out, "manifest.json"), JSON.stringify(manifest, null, 2) + "\n", "utf8");
  const lines = records.map((record) => JSON.stringify(record));
  fs.writeFileSync(path.join(out, "golden.jsonl"), lines.join("\n") + "\n", "utf8");
  return manifest;
}

function main(): number {
  const args = parseArgs(process.argv.slice(2));
  const runner: Runner = { command: args.cli, prefixArgs: [], label: path.relative(ROOT, args.cli).split(path.sep).join("/") };
  const manifest = buildGolden(runner, args.out, args.timeoutMs, args.filter);
  const kinds = Object.entries(manifest.kinds)
    .map(([kind, count]) => kind + "=" + String(count))
    .join(" ");
  process.stdout.write(
    "[golden] cases=" + String(manifest.case_count) +
      " commands=" + String(manifest.command_count) +
      " groups=" + String(manifest.group_count) +
      " top_level=" + String(manifest.top_level_count) +
      " error_paths=" + String(manifest.error_path_count) + "\n",
  );
  process.stdout.write("[golden] kinds: " + kinds + "\n");
  process.stdout.write("[golden] out: " + path.relative(ROOT, args.out).split(path.sep).join("/") + "\n");
  return 0;
}

if (import.meta.main) process.exitCode = main();