import { mkdtempSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

const exe = process.argv[2];
if (!exe) {
  console.error("usage: cli_entry_e2e.ts <gda executable>");
  process.exit(2);
}

const root = mkdtempSync(join(tmpdir(), "gda-cli-entry-"));
const env = { ...process.env };
delete env.GDA_BACKEND;
env.GDA_CLI_HOME = join(root, "cli-home");

interface Result {
  code: number;
  out: string;
  err: string;
}

async function run(args: string[], extraEnv: Record<string, string> = {}): Promise<Result> {
  const proc = Bun.spawn([exe, ...args], {
    cwd: root,
    env: { ...env, ...extraEnv },
    stdout: "pipe",
    stderr: "pipe",
  });
  const [out, err, code] = await Promise.all([
    new Response(proc.stdout).text(),
    new Response(proc.stderr).text(),
    proc.exited,
  ]);
  return { code, out, err };
}

const checks: Array<[string, (r: Result) => boolean, string]> = [
  [
    "get argv reaches composed parser",
    (r) => r.code !== 3 && !r.out.includes("unknown option --scene"),
    "gda get --scene Level/Player --property position",
  ],
  [
    "driver list stays reachable",
    (r) => r.code === 0 && r.out.includes("backends"),
    "gda driver list",
  ],
  [
    "driver list survives GDA_BACKEND injection",
    (r) => r.code === 0 && r.out.includes("backends"),
    "gda driver list with GDA_BACKEND",
  ],
  [
    "commands stays reachable",
    (r) => r.code === 0 && r.out.includes("commands"),
    "gda commands",
  ],
  [
    "commands survives GDA_BACKEND injection",
    (r) => r.code === 0 && r.out.includes("commands"),
    "gda commands with GDA_BACKEND",
  ],
  [
    "high risk verb without confirm exits 4",
    (r) => r.code === 4 && r.out.includes("CONFIRMATION_REQUIRED"),
    "gda set --scene Level/Player --property visible --value false",
  ],
  [
    "high risk verb with confirm passes the gate",
    (r) => r.code !== 4,
    "gda set --scene Level/Player --property visible --value false --confirm",
  ],
  [
    "illegal type hint exits 3 with usage envelope",
    (r) => r.code === 3 && r.out.includes("USAGE_ERROR"),
    "gda set --scene Level/Player --property visible --value false --type-hint NoSuchType --confirm",
  ],
  [
    "driver describe reflects resolvable dimensions only",
    (r) =>
      r.code === 0 &&
      r.out.includes('"scene"') &&
      r.out.includes('"singleton"') &&
      !r.out.includes('"monitor"'),
    "gda driver describe",
  ],
  [
    "composed get offline carries transport envelope shape",
    (r) =>
      r.code === 2 &&
      r.out.includes('"command":"get"') &&
      r.out.includes("TRANSPORT_FAILURE") &&
      r.out.includes('"request_sent":false') &&
      !(r.out + r.err).toLowerCase().includes("stack overflow"),
    "gda get --scene Level/Player --property position",
  ],
  [
    "batch top-level exits 3 with usage envelope and no stack overflow",
    (r) =>
      r.code === 3 &&
      r.out.includes("USAGE_ERROR") &&
      r.out.includes("unknown verb: batch") &&
      !(r.out + r.err).toLowerCase().includes("stack overflow") &&
      !(r.out + r.err).includes("terminate called"),
    "gda batch --help",
  ],
  [
    "session top-level exits 3 with usage envelope and no stack overflow",
    (r) =>
      r.code === 3 &&
      r.out.includes("USAGE_ERROR") &&
      r.out.includes("unknown verb: session") &&
      !(r.out + r.err).toLowerCase().includes("stack overflow") &&
      !(r.out + r.err).includes("terminate called"),
    "gda session --help",
  ],
  [
    "composed txn without confirm exits 4",
    (r) =>
      r.code === 4 &&
      r.out.includes("CONFIRMATION_REQUIRED") &&
      r.out.includes("confirmation required for txn") &&
      !(r.out + r.err).toLowerCase().includes("stack overflow"),
    "gda txn --scene Level/Player",
  ],
  [
    "composed txn with confirm reaches session target resolution offline",
    (r) =>
      r.code === 2 &&
      r.out.includes('"command":"txn"') &&
      r.out.includes("TRANSPORT_FAILURE") &&
      r.out.includes('"request_sent":false') &&
      !(r.out + r.err).toLowerCase().includes("stack overflow"),
    "gda txn --scene Level/Player --confirm",
  ],
  [
    "driver status reports default backend envelope",
    (r) =>
      r.code === 0 &&
      r.out.includes('"command":"driver.status"') &&
      r.out.includes('"default_backend"'),
    "gda driver status",
  ],
  [
    "commands manifest pins composed surface verbs",
    (r) =>
      r.code === 0 &&
      r.out.includes('"surface":"composed"') &&
      r.out.includes('"get"') &&
      r.out.includes('"txn"') &&
      !r.out.includes('"batch"') &&
      !r.out.includes('"session"'),
    "gda commands",
  ],
];

const explicit: Array<[string, string[], (r: Result) => boolean, Record<string, string>]> = [
  [
    "flag backend overrides invalid GDA_BACKEND",
    ["get", "--backend", "godot", "--scene", "X", "--property", "p"],
    (r) => r.code !== 3,
    { GDA_BACKEND: "blender" },
  ],
  [
    "invalid GDA_BACKEND without flag exits 3",
    ["get", "--scene", "X", "--property", "p"],
    (r) => r.code === 3 && r.out.includes("USAGE_ERROR"),
    { GDA_BACKEND: "blender" },
  ],
  [
    "invalid flag backend exits 3 with envelope",
    ["get", "--backend", "blender", "--scene", "X"],
    (r) => r.code === 3 && r.out.includes("USAGE_ERROR"),
    {},
  ],
  [
    "no-instance suggestion excludes deleted commands",
    ["get", "--scene", "Level/Player", "--property", "position"],
    (r) =>
      r.code === 2 &&
      r.err.includes("gda driver status") &&
      !r.err.includes("gda start") &&
      !r.err.includes("gda list"),
    { GDA_HOME: join(root, "no-instance-home"), GDA_USERDATA: join(root, "no-instance-userdata") },
  ],
  [
    "call without confirm exits 4",
    ["call", "--scene", ".", "--method", "get_position"],
    (r) => r.code === 4 && r.out.includes("CONFIRMATION_REQUIRED"),
    {},
  ],
  [
    "signal without confirm exits 4",
    ["signal", "--scene", ".", "--signal", "tree_exited"],
    (r) => r.code === 4 && r.out.includes("CONFIRMATION_REQUIRED"),
    {},
  ],
  [
    "exec without confirm exits 4",
    ["exec", "--scene", ".", "--value", "\"1 + 1\""],
    (r) => r.code === 4 && r.out.includes("CONFIRMATION_REQUIRED"),
    {},
  ],
  [
    "watch without confirm exits 4",
    ["watch", "--scene", ".", "--value", "0.2"],
    (r) => r.code === 4 && r.out.includes("CONFIRMATION_REQUIRED"),
    {},
  ],
  [
    "driver use godot succeeds",
    ["driver", "use", "godot"],
    (r) => r.code === 0 && r.out.includes("godot"),
    { GDA_CLI_HOME: join(process.cwd(), "gda_test_tmp", "gda-driver-use-home") },
  ],
  [
    "driver use unknown backend rejected",
    ["driver", "use", "bogus-backend"],
    (r) => r.code !== 0 && r.out.includes("USAGE_ERROR"),
    { GDA_CLI_HOME: join(process.cwd(), "gda_test_tmp", "gda-driver-use-home") },
  ],
  [
    "composed get with format text still emits JSON envelope",
    ["get", "--scene", "X", "--property", "p", "--format", "text"],
    (r) => r.code === 2 && r.out.includes("\"command\":\"get\""),
    {},
  ],
  [
    "process tool call without confirm exits 4",
    ["call", "--process", "get_game_state", "--args", "{\"action\":\"status\"}"],
    (r) => r.code === 4 && r.out.includes("CONFIRMATION_REQUIRED"),
    {},
  ],
  [
    "process tool call with confirm reaches target resolution offline",
    ["call", "--process", "get_game_state", "--args", "{\"action\":\"status\"}", "--confirm"],
    (r) =>
      r.code === 2 &&
      r.out.includes("\"command\":\"call\"") &&
      r.out.includes("TRANSPORT_FAILURE") &&
      r.out.includes("\"request_sent\":false"),
    {},
  ],
  [
    "process tool call rejects non-object args",
    ["call", "--process", "get_game_state", "--args", "[]", "--confirm"],
    (r) => r.code === 3 && r.out.includes("USAGE_ERROR") && r.out.includes("object"),
    {},
  ],
];

let failed = 0;
try {
  for (const [name, argv, accept, extraEnv] of explicit) {
    const result = await run(argv, extraEnv);
    const ok = accept(result);
    console.log((ok ? "PASS " : "FAIL ") + name + " [exit=" + result.code + "]");
    if (!ok) {
      failed++;
      console.log("  stdout: " + result.out.trim());
      console.log("  stderr: " + result.err.trim());
    }
  }
  for (const [name, accept, label] of checks) {
    const extra: Record<string, string> = label.includes("GDA_BACKEND") ? { GDA_BACKEND: "godot" } : {};
    const argv = label.includes("GDA_BACKEND")
      ? label.replace(" with GDA_BACKEND", "").replace(/^gda /, "").split(" ")
      : label.replace(/^gda /, "").split(" ");
    const result = await run(argv, extra);
    const ok = accept(result);
    console.log((ok ? "PASS " : "FAIL ") + name + " [exit=" + result.code + "]");
    if (!ok) {
      failed++;
      console.log("  stdout: " + result.out.trim());
      console.log("  stderr: " + result.err.trim());
    }
  }
} finally {
  rmSync(root, { recursive: true, force: true });
}
process.exit(failed === 0 ? 0 : 1);
