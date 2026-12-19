import { copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { basename, join, resolve } from "node:path";

const exe = process.argv[2];
if (!exe) {
  console.error("usage: cli_entry_e2e.ts <gda executable>");
  process.exit(2);
}

const tempRoot = resolve(process.env.GDA_TEST_TMPDIR || "gda_test_tmp");
mkdirSync(tempRoot, { recursive: true });
const root = mkdtempSync(join(tempRoot, "gda-cli-entry-"));
const env = { ...process.env };
delete env.GDA_BACKEND;
delete env.GDA_HOME;
delete env.GDA_USERDATA;
delete env.GDA_CLI_HOME;

const project = join(root, "project");
const data = join(project, ".gda");
const cliExe = join(data, "bin", basename(exe));
const cliHome = join(data, "cli");
mkdirSync(join(data, "bin"), { recursive: true });
mkdirSync(cliHome, { recursive: true });
writeFileSync(join(project, "project.godot"), "config_version=5\n");
writeFileSync(join(data, "install.json"), JSON.stringify({ schema_version: 1, scope: "project", version: "dev", components: ["cli", "plugin"] }));
copyFileSync(exe, cliExe);

interface Result {
  code: number;
  out: string;
  err: string;
}

async function run(args: string[], extraEnv: Record<string, string> = {}, input = ""): Promise<Result> {
  const proc = Bun.spawn([cliExe, ...args], {
    cwd: project,
    env: { ...env, ...extraEnv },
    stdin: new Blob([input]),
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
    "commands distinguish verbs from runtime operations",
    (r) => {
      if (r.code !== 0) return false;
      const data = JSON.parse(r.out).data;
      const operations = data.capabilities.exec.locator_overrides.runtime;
      return data.surface === "composed" && data.commands.includes("get") && data.commands.includes("txn") &&
        data.commands.includes("task get") && !data.commands.includes("batch") && !data.commands.includes("session") &&
        operations.local_ops.includes("session") && operations.game_ops.includes("input_sequence") &&
        Object.keys(data.capabilities).every(verb => data.commands.includes(verb));
    },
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
    {},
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
    ["exec", "--scene", ".", "--args", '{"expression":"1 + 1"}'],
    (r) => r.code === 4 && r.out.includes("CONFIRMATION_REQUIRED"),
    {},
  ],
  [
    "watch without confirm exits 4",
    ["watch", "--scene", "."],
    (r) => r.code === 4 && r.out.includes("CONFIRMATION_REQUIRED"),
    {},
  ],
  [
    "driver use godot succeeds",
    ["driver", "use", "godot"],
    (r) => r.code === 0 && r.out.includes("godot") &&
      JSON.parse(readFileSync(join(cliHome, "config.json"), "utf8")).default_backend === "godot" &&
      !existsSync(join(cliHome, "config.json.lock")),
    {},
  ],
  [
    "driver use unknown backend rejected",
    ["driver", "use", "bogus-backend"],
    (r) => r.code !== 0 && r.out.includes("USAGE_ERROR"),
    {},
  ],
  [
    "unknown output format rejected",
    ["get", "--scene", "X", "--property", "p", "--format", "text"],
    (r) => r.code === 3 && r.out.includes("USAGE_ERROR"),
    {},
  ],
  [
    "progressive flag help",
    ["call", "--args", "--help"],
    (r) => r.code === 0 && JSON.parse(r.out).data.args === "array",
    {},
  ],
  [
    "help after a partial write names the remaining parameters",
    ["set", "--scene", "Player", "--property=visible", "--help"],
    (r) => r.code === 0 && JSON.stringify(JSON.parse(r.out).data.remaining_required) === '["--value","--confirm"]',
    {},
  ],
  [
    "help never loads args files or dispatches confirmed writes",
    ["--project", "missing", "exec", "--scene", ".", "--args-file", "not-present.json", "--confirm", "--help"],
    (r) => r.code === 0 && JSON.parse(r.out).data.remaining_required.length === 0,
    { GDA_BACKEND: "invalid" },
  ],
  [
    "runtime locator narrows member options",
    ["get", "--runtime", "12", "--help"],
    (r) => r.code === 0 && !JSON.parse(r.out).data.next_flags.includes("--property"),
    {},
  ],
  [
    "verb help shorthand",
    ["get", "--help"],
    (r) => r.code === 0 && JSON.parse(r.out).command === "help",
    {},
  ],
  [
    "root help",
    [],
    (r) => r.code === 0 && JSON.parse(r.out).data.commands.includes("get"),
    {},
  ],
];

let failed = 0;
try {
  const preview = await run(["driver", "use", "godot", "--help"]);
  if (preview.code !== 0 || JSON.parse(preview.out).command !== "help" || existsSync(join(cliHome, "config.json"))) {
    throw new Error("driver help must not write configuration");
  }
  writeFileSync(join(project, "args.json"), JSON.stringify(["hello world", 1]));
  writeFileSync(join(project, "options.json"), JSON.stringify({ max_depth: 2 }));
  writeFileSync(join(project, "invalid.json"), "{");
  const get = ["get", "--scene", ".", "--as", "root"];
  const call = ["call", "--memory", "root", "--method", "example", "--args-file", "args.json"];
  const batch = (...steps: string[][]) => steps.map((step) => JSON.stringify(step)).join("\n");
  const cases: Array<[string, string[], string, number]> = [
    ["one offline batch receipt", ["--batch", "--backend", "godot", "--id", "absent", "--wait", "1"], batch(get, [...call, "--confirm"]), 2],
    ["later missing confirmation", ["--batch"], batch(get, call), 4],
    ["resource locator requires confirmation", ["get", "--resource", "res://a.tres"], "", 4],
    ["managed read requires confirmation", ["get", "--managed", ".", "--property", "Health"], "", 4],
    ["managed list requires confirmation", ["list", "--managed", "."], "", 4],
    ["managed write requires confirmation", ["set", "--managed", ".", "--property", "Health", "--value", "1"], "", 4],
    ["managed call requires confirmation", ["call", "--managed", ".", "--method", "Heal"], "", 4],
    ["runtime poll reaches target", ["get", "--runtime", "1"], "", 2],
    ["runtime request ID must be positive", ["get", "--runtime", "0"], "", 3],
    ["runtime execution requires confirmation", ["exec", "--runtime", "0", "--args", '{"code":"return 1"}'], "", 4],
    ["no blanket confirmation", ["--batch", "--confirm"], batch(get, call), 3],
    ["mixed selectors", ["--batch", "--id", "a", "--project", root], batch(get), 3],
    ["step selector", ["--batch", "--id", "a"], batch(get, [...get, "--id=b"]), 3],
    ["step timeout", ["--batch"], batch([...get, "--timeout", "1"]), 3],
    ["invalid timeout", ["--batch", "--timeout", "NaN"], batch(get), 3],
    ["invalid wait", ["--batch", "--wait", "later"], batch(get), 3],
    ["step backend", ["--batch"], batch([...get, "--backend", "godot"]), 3],
    ["step extra option", ["--batch"], batch([...get, "--pretty"]), 3],
    ["non-array row", ["--batch"], batch(get) + "\nget --scene .", 3],
    ["non-string row element", ["--batch"], '["get",false]', 3],
    ["empty batch", ["--batch"], "", 3],
    ["object args file", ["tree", "--scene", ".", "--args-file=options.json"], "", 2],
    ["invalid args file", ["tree", "--scene", ".", "--args-file", "invalid.json"], "", 3],
    ["conflicting args", ["tree", "--scene", ".", "--args-file", "options.json", "--args", "{}"], "", 3],
    ["negative JSON number", ["set", "--scene", ".", "--property", "x", "--value", "-1", "--confirm"], "", 2],
  ];
  for (const [name, argv, input, expected] of cases) {
    const result = await run(argv, {}, input);
    const envelope = JSON.parse(result.out);
    const ok = result.code === expected && envelope.error?.request_sent === false &&
      (expected !== 2 || !argv.includes("--batch") || envelope.command === "batch");
    console.log((ok ? "PASS " : "FAIL ") + name + " [exit=" + result.code + "]");
    if (!ok) failed++;
  }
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