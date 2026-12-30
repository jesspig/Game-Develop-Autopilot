import { appendFileSync, copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, utimesSync, writeFileSync } from "node:fs";
import { basename, join, resolve } from "node:path";

const exe = process.argv[2];
if (!exe) {
  console.error("usage: cli_entry_e2e.ts <gda executable> [contract server]");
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

async function run(args: string[], extraEnv: Record<string, string> = {}, input = "", cwd = project): Promise<Result> {
  const proc = Bun.spawn([cliExe, ...args], {
    cwd,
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
  [
    "field projection keeps requested keys",
    ["commands", "--fields", "commands,flags"],
    (r) =>
      r.code === 0 &&
      Object.keys(JSON.parse(r.out).data).sort().join(",") === "commands,flags",
    {},
  ],
  [
    "empty field list exits 3",
    ["commands", "--fields", ","],
    (r) => r.code === 3 && r.out.includes("USAGE_ERROR"),
    {},
  ],
  [
    "piped output stays compact with pure JSON stdout",
    ["get", "--scene", ".", "--property", "name"],
    (r) =>
      r.code === 2 &&
      !r.out.trim().includes("\n") &&
      JSON.parse(r.out).ok === false &&
      r.err.includes("[gda]"),
    {},
  ],
  [
    "pretty output spans lines",
    ["driver", "list", "--pretty"],
    (r) => r.code === 0 && r.out.trim().includes("\n") && JSON.parse(r.out).ok === true,
    {},
  ],
  [
    "command contract registers args-file and stdin",
    ["commands", "--format", "json"],
    (r) => {
      if (r.code !== 0) return false;
      const data = JSON.parse(r.out).data;
      return data.flags.includes("--args-file") &&
        data.capabilities.call.flags.includes("--args-file") &&
        data.args_file.flag === "--args-file" &&
        data.args_file.stdin === "-" &&
        data.args_file.batch_stdin === false &&
        data.contract.args_file.stdin === "-";
    },
    {},
  ],
  [
    "args-file help names standard input",
    ["call", "--args-file", "--help"],
    (r) => {
      if (r.code !== 0) return false;
      const data = JSON.parse(r.out).data;
      return data.description.includes("standard input") && data.stdin === "-" && data.batch_stdin === false;
    },
    {},
  ],
  [
    "contract freezes six exit code semantics",
    ["commands", "--format", "json"],
    (r) => {
      if (r.code !== 0) return false;
      const codes = JSON.parse(r.out).data.contract.exit_codes;
      return codes.success === 0 && codes.tool_failure === 1 && codes.transport_failure === 2 &&
        codes.usage_error === 3 && codes.confirmation_required === 4 && codes.interrupted === 130;
    },
    {},
  ],
  [
    "unconfirmed write exits 4 without sending a request",
    ["set", "--scene", ".", "--property", "visible", "--value", "true"],
    (r) => {
      if (r.code !== 4) return false;
      const envelope = JSON.parse(r.out);
      return envelope.ok === false && envelope.error.code === "CONFIRMATION_REQUIRED" &&
        envelope.error.request_sent === false && envelope.data === null;
    },
    {},
  ],
  [
    "commands filter by verb and dimension",
    ["commands", "--verb", "get", "--dimension", "scene"],
    (r) => {
      if (r.code !== 0) return false;
      const data = JSON.parse(r.out).data;
      return data.filter.verb === "get" && data.filter.dimension === "scene" &&
        data.commands.join(",") === "get" &&
        Object.keys(data.capabilities).join(",") === "get" &&
        data.capabilities.get.ref_dimensions.join(",") === "scene" &&
        data.capabilities.get.confirm === false;
    },
    {},
  ],
  [
    "commands filter by dimension only",
    ["commands", "--dimension", "runtime"],
    (r) => {
      if (r.code !== 0) return false;
      const data = JSON.parse(r.out).data;
      return data.commands.join(",") === "get,exec" &&
        data.capabilities.get.ref_dimensions.join(",") === "runtime" &&
        data.capabilities.exec.ref_dimensions.join(",") === "runtime" &&
        data.capabilities.exec.confirm === true;
    },
    {},
  ],
  [
    "log stream appears in command list",
    ["commands"],
    (r) => r.code === 0 && r.out.includes("log stream"),
    {},
  ],
  [
    "log stream rejects invalid source",
    ["log", "stream", "--source", "invalid"],
    (r) => r.code === 3 && r.out.includes("USAGE_ERROR"),
    {},
  ],
  [
    "log stream rejects invalid duration",
    ["log", "stream", "--duration", "999"],
    (r) => r.code === 3 && r.out.includes("USAGE_ERROR"),
    {},
  ],
  [
    "log stream rejects invalid max-events",
    ["log", "stream", "--max-events", "9999"],
    (r) => r.code === 3 && r.out.includes("USAGE_ERROR"),
    {},
  ],
  [
    "commands filter rejects unknown verb",
    ["commands", "--verb", "nope"],
    (r) => r.code === 3 && r.out.includes("USAGE_ERROR") && r.out.includes("unknown verb"),
    {},
  ],
  [
    "commands filter rejects unknown dimension",
    ["commands", "--dimension", "nope"],
    (r) => r.code === 3 && r.out.includes("USAGE_ERROR") && r.out.includes("unknown dimension"),
    {},
  ],
  [
    "commands filter with unmatched combination is empty",
    ["commands", "--verb", "tree", "--dimension", "runtime"],
    (r) => {
      if (r.code !== 0) return false;
      const data = JSON.parse(r.out).data;
      return data.commands.length === 0 && Object.keys(data.capabilities).length === 0;
    },
    {},
  ],
  [
    "dry run validates a read without connecting",
    ["--dry-run", "get", "--scene", ".", "--property", "name"],
    (r) => {
      if (r.code !== 0) return false;
      const data = JSON.parse(r.out).data;
      return data.dry_run === true && data.steps === 1 && data.plan.length === 1 &&
        data.plan[0].verb === "get" && data.plan[0].requires_confirm === false &&
        data.plan[0].ref.dimension === "scene" && data.plan[0].ref.value === ".";
    },
    {},
  ],
  [
    "dry run does not bypass confirmation",
    ["--dry-run", "set", "--scene", ".", "--property", "visible", "--value", "true"],
    (r) => {
      if (r.code !== 4) return false;
      const envelope = JSON.parse(r.out);
      return envelope.error.code === "CONFIRMATION_REQUIRED" && envelope.error.request_sent === false;
    },
    {},
  ],
  [
    "dry run accepts a confirmed write",
    ["--dry-run", "set", "--scene", ".", "--property", "visible", "--value", "true", "--confirm"],
    (r) => {
      if (r.code !== 0) return false;
      const data = JSON.parse(r.out).data;
      return data.dry_run === true && data.steps === 1 && data.plan[0].verb === "set" &&
        data.plan[0].confirm === true && data.plan[0].requires_confirm === true;
    },
    {},
  ],
  [
    "dry run rejects invalid target",
    ["--dry-run", "get", "--object-id", "abc", "--property", "name"],
    (r) => r.code === 3 && r.out.includes("USAGE_ERROR"),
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
    ["stdin args file", ["tree", "--scene", ".", "--args-file", "-"], '{"max_depth":2}', 2],
    ["invalid stdin args file", ["tree", "--scene", ".", "--args-file", "-"], "{", 3],
    ["stdin args file rejected inside batch", ["--batch"], batch(["tree", "--scene", ".", "--args-file", "-"]), 3],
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
  const batchDryRun = await run(["--dry-run", "--batch"], {}, batch(get, [...call, "--confirm"]));
  const batchDryRunData = batchDryRun.code === 0 ? JSON.parse(batchDryRun.out).data : null;
  const batchDryRunOk = batchDryRunData !== null && batchDryRunData.dry_run === true &&
    batchDryRunData.steps === 2 && batchDryRunData.plan.length === 2 &&
    batchDryRunData.plan[0].verb === "get" && batchDryRunData.plan[1].verb === "call" &&
    batchDryRunData.plan[1].ref.dimension === "memory" && batchDryRunData.plan[1].member.kind === "method";
  console.log((batchDryRunOk ? "PASS " : "FAIL ") + "dry run validates batch plan [exit=" + batchDryRun.code + "]");
  if (!batchDryRunOk) {
    failed++;
    console.log("  stdout: " + batchDryRun.out.trim());
    console.log("  stderr: " + batchDryRun.err.trim());
  }
  const batchDryRunUnconfirmed = await run(["--dry-run", "--batch"], {}, batch(get, call));
  const batchDryRunUnconfirmedEnvelope = JSON.parse(batchDryRunUnconfirmed.out);
  const batchDryRunUnconfirmedOk = batchDryRunUnconfirmed.code === 4 &&
    batchDryRunUnconfirmedEnvelope.error?.code === "CONFIRMATION_REQUIRED" &&
    batchDryRunUnconfirmedEnvelope.error?.request_sent === false;
  console.log((batchDryRunUnconfirmedOk ? "PASS " : "FAIL ") + "dry run batch does not bypass confirmation [exit=" + batchDryRunUnconfirmed.code + "]");
  if (!batchDryRunUnconfirmedOk) {
    failed++;
    console.log("  stdout: " + batchDryRunUnconfirmed.out.trim());
    console.log("  stderr: " + batchDryRunUnconfirmed.err.trim());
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
    const extra: Record<string, string> = label.includes("GDA_BACKEND") ? { GDA_BACKEND: "blender" } : {};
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
  const editorSeg1 = join(data, "logs", "editor-output", "segments", "20260101T000000Z-100-editor");
  const editorSeg2 = join(data, "logs", "editor-output", "segments", "20260101T000001Z-100-editor");
  const debuggerSeg = join(data, "logs", "debugger", "runs", "20260101T000000Z-200-game");
  mkdirSync(editorSeg1, { recursive: true });
  mkdirSync(editorSeg2, { recursive: true });
  mkdirSync(debuggerSeg, { recursive: true });
  const editorLog1 = join(editorSeg1, "output.log");
  const editorLog2 = join(editorSeg2, "output.log");
  writeFileSync(editorLog1, "[1] first editor line\n");
  writeFileSync(join(debuggerSeg, "events.jsonl"), '{"seq":1,"type":"console.message","message":"game boot"}\n');

  const logHelp = await run(["log", "--help"]);
  const logHelpOk = logHelp.code === 0 && JSON.stringify(JSON.parse(logHelp.out).data.usage).includes("gda log tail") && JSON.stringify(JSON.parse(logHelp.out).data.usage).includes("gda log stream");
  console.log((logHelpOk ? "PASS " : "FAIL ") + "log tail appears in help [exit=" + logHelp.code + "]");
  if (!logHelpOk) failed++;

  const first = await run(["log", "tail", "--source", "editor"]);
  const firstData = first.code === 0 ? JSON.parse(first.out).data : null;
  const firstOk = firstData !== null && firstData.lines.length === 1 &&
    firstData.lines[0].line === "[1] first editor line" &&
    firstData.unredacted === true && typeof firstData.cursors.editor === "string";
  console.log((firstOk ? "PASS " : "FAIL ") + "log tail reads editor output [exit=" + first.code + "]");
  if (!firstOk) {
    failed++;
    console.log("  stdout: " + first.out.trim());
  }

  const cursor1 = firstData === null ? "" : firstData.cursors.editor;
  appendFileSync(editorLog1, "[2] second editor line\n");
  const second = await run(["log", "tail", "--source", "editor", "--cursor", cursor1]);
  const secondData = second.code === 0 ? JSON.parse(second.out).data : null;
  const secondOk = secondData !== null && secondData.lines.length === 1 &&
    secondData.lines[0].line === "[2] second editor line";
  console.log((secondOk ? "PASS " : "FAIL ") + "log tail resumes after appended line [exit=" + second.code + "]");
  if (!secondOk) {
    failed++;
    console.log("  stdout: " + second.out.trim());
  }

  const cursor2 = secondData === null ? "" : secondData.cursors.editor;
  writeFileSync(editorLog2, "[3] line after editor restart\n");
  const across = await run(["log", "tail", "--source", "editor", "--cursor", cursor2]);
  const acrossData = across.code === 0 ? JSON.parse(across.out).data : null;
  const acrossOk = acrossData !== null && acrossData.lines.length === 1 &&
    acrossData.lines[0].line === "[3] line after editor restart" &&
    acrossData.lines[0].segment.includes("20260101T000001Z");
  console.log((acrossOk ? "PASS " : "FAIL ") + "log tail follows a new segment after restart [exit=" + across.code + "]");
  if (!acrossOk) {
    failed++;
    console.log("  stdout: " + across.out.trim());
  }

  // 编辑器末段保留两行，确保 --limit 1 的截断判定不依赖 CLI 运行目录名字典序。
  appendFileSync(editorLog2, "[4] trailing editor line\n");
  const advanceEditor = await run(["log", "tail", "--source", "editor", "--cursor",
    acrossData === null ? "" : acrossData.cursors.editor]);
  const advanceEditorData = advanceEditor.code === 0 ? JSON.parse(advanceEditor.out).data : null;
  const editorTailCursor = advanceEditorData === null ? "" : advanceEditorData.cursors.editor;
  const allFirst = await run(["log", "tail", "--limit", "1"]);
  const allFirstData = allFirst.code === 0 ? JSON.parse(allFirst.out).data : null;
  const allFirstOk = allFirstData !== null && allFirstData.lines.length >= 3 && allFirstData.truncated === true &&
    Object.keys(allFirstData.cursors).sort().join(",") === "cli,debugger,editor,plugin";
  console.log((allFirstOk ? "PASS " : "FAIL ") + "log tail truncates with combined cursor [exit=" + allFirst.code + "]");
  if (!allFirstOk) {
    failed++;
    console.log("  stdout: " + allFirst.out.trim());
  }

  if (allFirstData !== null) {
    const allNext = await run(["log", "tail", "--cursor", JSON.stringify(allFirstData.cursors)]);
    const allNextData = allNext.code === 0 ? JSON.parse(allNext.out).data : null;
    const allNextOk = allNextData !== null &&
      !allNextData.lines.some((line: { line: string }) =>
        line.line.includes("[1] first editor line") ||
        line.line.includes("[3] line after editor restart") ||
        line.line.includes("game boot")) &&
      allNextData.lines.some((line: { source: string }) => line.source === "cli");
    console.log((allNextOk ? "PASS " : "FAIL ") + "log tail resumes all sources without duplicates [exit=" + allNext.code + "]");
    if (!allNextOk) {
      failed++;
      console.log("  stdout: " + allNext.out.trim());
    }
  }

  const badCursor = await run(["log", "tail", "--source", "editor", "--cursor",
    "v1/editor/editor-output/segments/../..//1"]);
  const badCursorOk = badCursor.code === 3 && badCursor.out.includes("USAGE_ERROR");
  console.log((badCursorOk ? "PASS " : "FAIL ") + "log tail rejects malformed cursor [exit=" + badCursor.code + "]");
  if (!badCursorOk) failed++;

  const badSource = await run(["log", "tail", "--source", "bogus"]);
  const badSourceOk = badSource.code === 3 && badSource.out.includes("USAGE_ERROR");
  console.log((badSourceOk ? "PASS " : "FAIL ") + "log tail rejects unknown source [exit=" + badSource.code + "]");
  if (!badSourceOk) failed++;

  const partialDir = join(data, "logs", "editor-output", "segments", "20260101T000002Z-100-editor");
  mkdirSync(partialDir, { recursive: true });
  const partialPath = join(partialDir, "output.log");
  writeFileSync(partialPath, "par");
  const partialFirst = await run(["log", "tail", "--source", "editor", "--cursor", editorTailCursor]);
  const partialFirstData = partialFirst.code === 0 ? JSON.parse(partialFirst.out).data : null;
  const partialFirstOk = partialFirstData !== null && partialFirstData.lines.length === 0 &&
    partialFirstData.cursors.editor.includes("20260101T000002Z");
  console.log((partialFirstOk ? "PASS " : "FAIL ") + "log tail defers incomplete final line [exit=" + partialFirst.code + "]");
  if (!partialFirstOk) failed++;

  if (partialFirstData !== null) {
    appendFileSync(partialPath, "tial\n");
    const partialNext = await run(["log", "tail", "--source", "editor", "--cursor", partialFirstData.cursors.editor]);
    const partialNextData = partialNext.code === 0 ? JSON.parse(partialNext.out).data : null;
    const partialNextOk = partialNextData !== null && partialNextData.lines.length === 1 &&
      partialNextData.lines[0].line === "partial";
    console.log((partialNextOk ? "PASS " : "FAIL ") + "log tail consumes completed final line once [exit=" + partialNext.code + "]");
    if (!partialNextOk) failed++;
  }

  const explicitProject = await run(["--project", project, "log", "tail", "--source", "editor", "--cursor", cursor2],
    {}, "", tempRoot);
  const explicitProjectOk = explicitProject.code === 0 &&
    JSON.parse(explicitProject.out).data.lines.some((line: { line: string }) => line.line.includes("[3] line after editor restart"));
  console.log((explicitProjectOk ? "PASS " : "FAIL ") + "log tail honors --project outside cwd [exit=" + explicitProject.code + "]");
  if (!explicitProjectOk) failed++;

  const missingProject = await run(["--project", join(root, "missing"), "log", "tail"], {}, "", tempRoot);
  const missingProjectOk = missingProject.code === 3 && missingProject.out.includes("USAGE_ERROR");
  console.log((missingProjectOk ? "PASS " : "FAIL ") + "log tail rejects invalid --project [exit=" + missingProject.code + "]");
  if (!missingProjectOk) failed++;

  const cursorProbe = await run(["log", "tail", "--limit", "1"]);
  const cursorProbeData = cursorProbe.code === 0 ? JSON.parse(cursorProbe.out).data : null;
  if (cursorProbeData !== null) {
    const truncatedResume = await run(["log", "tail", "--limit", "1", "--cursor", JSON.stringify(cursorProbeData.cursors)]);
    const truncatedResumeData = truncatedResume.code === 0 ? JSON.parse(truncatedResume.out).data : null;
    const truncatedResumeOk = truncatedResumeData !== null &&
      Object.keys(truncatedResumeData.cursors).sort().join(",") === "cli,debugger,editor,plugin";
    console.log((truncatedResumeOk ? "PASS " : "FAIL ") + "log tail keeps cursors for all sources on truncation [exit=" + truncatedResume.code + "]");
    if (!truncatedResumeOk) failed++;
  }

  const sessionDir = join(data, "logs", "debugger", "sessions");
  mkdirSync(sessionDir, { recursive: true });
  writeFileSync(join(editorSeg1, "meta.json"), JSON.stringify({
    schema_version: 1, kind: "gda.editor_output.segment", source: "editor_output",
    segment_id: "20260101T000000Z-100-editor", started_at_ms: 1767225600000,
    pid: 100, bytes: 39, complete: true, end_reason: "game.launch",
  }));
  writeFileSync(join(debuggerSeg, "meta.json"), JSON.stringify({
    schema_version: 1, kind: "gda.debugger.run", run_id: "20260101T000000Z-200-game",
    started_at_ms: 1767225600100, pid: 200, complete: true,
  }));
  writeFileSync(join(sessionDir, "editor-3-20260101T000000Z-abcd1234.json"), JSON.stringify({
    schema_version: 1, kind: "gda.debugger.editor_session", debugger_session_id: 3,
    editor_pid: 100, game_run_id: "20260101T000000Z-200-game", status: "linked",
    scene_ready: true, started_at_ms: 1767225600050,
  }));
  const debuggerEvents = join(debuggerSeg, "events.jsonl");
  appendFileSync(debuggerEvents, '{"seq":2,"ts_ms":1767225600200,"ts":"2026-01-01T00:00:02.200Z","severity":"warning","type":"debugger.error","request_id":"req-secret-9","game_run_id":"20260101T000000Z-200-game","message":"token=\\"abc123\\"","data":{"api_key":"super-secret","nested":{"password":"p@ss"}},"token":"xyz"}\n');

  const redactedTail = await run(["log", "tail", "--source", "debugger"]);
  const redactedData = redactedTail.code === 0 ? JSON.parse(redactedTail.out).data : null;
  const redactedOk = redactedData !== null && redactedData.redacted === true &&
    redactedData.unredacted === true && redactedData.redaction_marker === "[redacted]" &&
    redactedData.rotation.max_files === 24 && redactedData.rotation.max_bytes === 2147483648 &&
    redactedData.lines.some((line: { line: string }) =>
      line.line.includes('"api_key":"[redacted]"') && line.line.includes('"password":"[redacted]"')) &&
    !redactedTail.out.includes("super-secret") && !redactedTail.out.includes("p@ss") &&
    !redactedTail.out.includes("abc123");
  console.log((redactedOk ? "PASS " : "FAIL ") + "log tail redacts structured output at read time [exit=" + redactedTail.code + "]");
  if (!redactedOk) {
    failed++;
    console.log("  stdout: " + redactedTail.out.trim());
  }

  const diskRaw = readFileSync(debuggerEvents, "utf8");
  const plainSeg = join(editorSeg2, "output.log");
  const sensitiveField = "api" + "_key";
  appendFileSync(plainSeg, sensitiveField + '="disk-secret"\n');
  const plainTail = await run(["log", "tail", "--source", "editor", "--cursor", acrossData === null ? "" : acrossData.cursors.editor]);
  const plainData = plainTail.code === 0 ? JSON.parse(plainTail.out).data : null;
  const plainOk = diskRaw.includes("super-secret") && plainData !== null &&
    plainData.lines.some((line: { line: string }) => line.line === sensitiveField + '="[redacted]"') &&
    !plainTail.out.includes("disk-secret");
  console.log((plainOk ? "PASS " : "FAIL ") + "log tail redacts plain text while disk keeps original [exit=" + plainTail.code + "]");
  if (!plainOk) {
    failed++;
    console.log("  stdout: " + plainTail.out.trim());
  }

  const rawTail = await run(["log", "tail", "--source", "debugger"], { GDA_DESENSITIZE: "0" });
  const rawData = rawTail.code === 0 ? JSON.parse(rawTail.out).data : null;
  const rawOk = rawData !== null && rawData.redacted === false &&
    rawTail.out.includes("super-secret");
  console.log((rawOk ? "PASS " : "FAIL ") + "GDA_DESENSITIZE=0 disables read-time redaction [exit=" + rawTail.code + "]");
  if (!rawOk) failed++;

  const status = await run(["log", "status"]);
  const statusData = status.code === 0 ? JSON.parse(status.out).data : null;
  const statusOk = statusData !== null &&
    Object.keys(statusData.sources).sort().join(",") === "cli,debugger,editor,plugin" &&
    statusData.rotation.max_files === 24 && statusData.rotation.max_bytes === 2147483648 &&
    statusData.desensitize.redact_on_read === true && statusData.desensitize.disk_unredacted === true &&
    statusData.links.some((link: { game_run_id: string; editor_segment_id: string }) =>
      link.game_run_id === "20260101T000000Z-200-game" &&
      link.editor_segment_id === "20260101T000000Z-100-editor");
  console.log((statusOk ? "PASS " : "FAIL ") + "log status reports segments rotation desensitize and links [exit=" + status.code + "]");
  if (!statusOk) {
    failed++;
    console.log("  stdout: " + status.out.trim());
  }

  const unified = await run(["log", "tail", "--source", "all", "--since", "1767225600200",
    "--type", "debugger.error", "--severity", "warning", "--request-id", "req-secret-9"]);
  const unifiedData = unified.code === 0 ? JSON.parse(unified.out).data : null;
  const unifiedOk = unifiedData !== null && unifiedData.lines.length === 1 &&
    unifiedData.lines[0].type === "debugger.error" &&
    unifiedData.lines[0].request_id === "req-secret-9" &&
    unifiedData.lines[0].game_run_id === "20260101T000000Z-200-game" &&
    unifiedData.segments.some((seg: { source: string; end_reason: string; complete: boolean }) =>
      seg.source === "editor" && seg.end_reason === "game.launch" && seg.complete === true);
  console.log((unifiedOk ? "PASS " : "FAIL ") + "log tail filters unified events and exposes segment metadata [exit=" + unified.code + "]");
  if (!unifiedOk) {
    failed++;
    console.log("  stdout: " + unified.out.trim());
  }

  const expiredDir = join(data, "logs", "editor-output", "segments", "20260101T000003Z-100-expired");
  mkdirSync(expiredDir, { recursive: true });
  const expiredCursor = "v1/editor/editor-output/segments/20260101T000003Z-100-expired/0";
  rmSync(expiredDir, { recursive: true, force: true });
  const expired = await run(["log", "tail", "--source", "editor", "--cursor", expiredCursor]);
  const expiredOk = expired.code === 3 && expired.out.includes("USAGE_ERROR") &&
    expired.out.includes("cursor segment expired");
  console.log((expiredOk ? "PASS " : "FAIL ") + "log tail rejects expired cursor explicitly [exit=" + expired.code + "]");
  if (!expiredOk) {
    failed++;
    console.log("  stdout: " + expired.out.trim());
  }

  const waitCursor = plainData === null ? "" : plainData.cursors.editor;
  const waitProc = Bun.spawn([cliExe, "--wait", "1", "log", "tail", "--source", "editor", "--cursor", waitCursor], {
    cwd: project, env, stdin: new Blob([]), stdout: "pipe", stderr: "pipe",
  });
  await new Promise((done) => setTimeout(done, 250));
  appendFileSync(join(partialDir, "output.log"), "[4] waited line\n");
  const [waitOut, , waitCode] = await Promise.all([
    new Response(waitProc.stdout).text(), new Response(waitProc.stderr).text(), waitProc.exited,
  ]);
  const waitData = waitCode === 0 ? JSON.parse(waitOut).data : null;
  const waitOk = waitData !== null && waitData.lines.some((line: { line: string }) => line.line === "[4] waited line");
  console.log((waitOk ? "PASS " : "FAIL ") + "log tail waits for new local lines [exit=" + waitCode + "]");
  if (!waitOk) {
    failed++;
    console.log("  stdout: " + waitOut.trim());
  }

  const statusBadSource = await run(["log", "status", "--source", "bogus"]);
  const statusBadOk = statusBadSource.code === 3 && statusBadSource.out.includes("USAGE_ERROR");
  console.log((statusBadOk ? "PASS " : "FAIL ") + "log status rejects unknown source [exit=" + statusBadSource.code + "]");
  if (!statusBadOk) failed++;


  const cliRuns = join(data, "logs", "cli", "operations", "runs");
  const oldNow = Date.now() / 1000 + 10;
  for (let i = 0; i < 26; ++i) {
    const dir = join(cliRuns, "run-old-" + String(i).padStart(2, "0"));
    mkdirSync(dir, { recursive: true });
    writeFileSync(join(dir, "events.jsonl"), "evt\n");
    const stamp = oldNow + i;
    utimesSync(dir, stamp, stamp);
  }
  await run(["driver", "list"]);
  const cliKept = readdirSync(cliRuns);
  const cliRotationOk = cliKept.length <= 24 && !cliKept.includes("run-old-00") && cliKept.includes("run-old-25");
  console.log((cliRotationOk ? "PASS " : "FAIL ") + "cli operation runs rotate oldest first [count=" + cliKept.length + "]");
  if (!cliRotationOk) failed++;

  const contractServerExe = process.argv[3];
  if (contractServerExe) {
    const fixtures = join(import.meta.dir, "..", "contract", "fixtures");
    const token = JSON.parse(readFileSync(join(fixtures, "auth_request.json"), "utf8")).params.gda_token;
    const server = Bun.spawn([contractServerExe, fixtures, "pending"], {
      cwd: resolve("."), stdout: "pipe", stderr: "pipe",
    });
    try {
      const reader = server.stdout.getReader();
      const first = await reader.read();
      reader.releaseLock();
      const banner = first.value ? new TextDecoder().decode(first.value) : "";
      const port = Number(/port=(\d+)/.exec(banner)?.[1]);
      if (!(port > 0)) throw new Error("contract server did not report a port: " + banner);

      const contractProject = join(root, "task-result-project");
      const contractData = join(contractProject, ".gda");
      const contractCli = join(contractData, "bin", basename(exe));
      mkdirSync(join(contractData, "bin"), { recursive: true });
      mkdirSync(join(contractData, "instances"), { recursive: true });
      writeFileSync(join(contractProject, "project.godot"), "config_version=5\n");
      writeFileSync(join(contractData, "install.json"),
        JSON.stringify({ schema_version: 1, scope: "project", version: "dev", components: ["cli", "plugin"] }));
      copyFileSync(exe, contractCli);
      const instanceId = "gda-test-contract";
      const now = Date.now();
      writeFileSync(join(contractData, "instances", instanceId + ".json"), JSON.stringify({
        instance_id: instanceId,
        pid: process.pid,
        project_path: contractProject.replace(/\\/g, "/"),
        gda_home: contractData.replace(/\\/g, "/"),
        version: "dev",
        started_at: now,
        endpoints: { ipc: {
          auth: "token", created_at: now, framing: "length-prefixed-json",
          host: "127.0.0.1", kind: "tcp", pid: process.pid, port,
          protocol: "gcp-native", token, version: 1,
        } },
      }));
      const g = ["--project", contractProject, "--backend", "godot"];
      const contractRun = async (args: string[], input = ""): Promise<Result> => {
        const proc = Bun.spawn([contractCli, ...args], {
          cwd: contractProject, env, stdin: new Blob([input]), stdout: "pipe", stderr: "pipe",
        });
        const [out, err, code] = await Promise.all([
          new Response(proc.stdout).text(), new Response(proc.stderr).text(), proc.exited,
        ]);
        return { code, out, err };
      };

      const pending = await contractRun(["get", "--scene", ".", "--property", "name", "--wait", "0", ...g]);
      const pendingEnvelope = pending.code === 0 ? JSON.parse(pending.out) : null;
      const taskId = pendingEnvelope?.data?.task_id;
      const fetched = taskId
        ? await contractRun(["task", "get", taskId, "--wait", "2", ...g])
        : { code: -1, out: "", err: "no task_id" };
      const fetchedEnvelope = fetched.code === 0 ? JSON.parse(fetched.out) : null;
      const fetchedOk = fetchedEnvelope?.ok === true && fetchedEnvelope?.data?.value === "Root";
      console.log((fetchedOk ? "PASS " : "FAIL ") + "task get retrieves pending result from another CLI process [exit=" + fetched.code + "]");
      if (!fetchedOk) {
        failed++;
        console.log("  stdout: " + fetched.out.trim());
      }

      const waited = await contractRun(["--wait", "2", "get", "--scene", ".", "--property", "name", ...g]);
      const waitedEnvelope = waited.code === 0 ? JSON.parse(waited.out) : null;
      const waitedOk = waitedEnvelope?.ok === true && waitedEnvelope?.data?.value === "Root";
      console.log((waitedOk ? "PASS " : "FAIL ") + "--wait retrieves pending result [exit=" + waited.code + "]");
      if (!waitedOk) {
        failed++;
        console.log("  stdout: " + waited.out.trim());
      }

      const stepLine = JSON.stringify(["get", "--scene", ".", "--property", "name"]) + "\n";
      const batched = await contractRun(["--batch", "--wait", "2", ...g], stepLine);
      const batchEnvelope = batched.code === 0 ? JSON.parse(batched.out) : null;
      const batchOk = batchEnvelope?.ok === true &&
        (batchEnvelope?.data?.value === "Root" || batchEnvelope?.data?.results?.[0]?.value === "Root");
      console.log((batchOk ? "PASS " : "FAIL ") + "--batch retrieves pending result [exit=" + batched.code + "]");
      if (!batchOk) {
        failed++;
        console.log("  stdout: " + batched.out.trim());
      }

      const bomBatch = await contractRun(["--batch", "--dry-run"], "\uFEFF" + stepLine);
      const bomEnvelope = bomBatch.code === 0 ? JSON.parse(bomBatch.out) : null;
      const bomOk = bomEnvelope?.ok === true && bomEnvelope?.data?.dry_run === true &&
        bomEnvelope?.data?.plan?.[0]?.verb === "get";
      console.log((bomOk ? "PASS " : "FAIL ") + "--batch accepts UTF-8 BOM on stdin [exit=" + bomBatch.code + "]");
      if (!bomOk) {
        failed++;
        console.log("  stdout: " + bomBatch.out.trim());
      }
    } finally {
      server.kill();
      await server.exited;
    }
  }

  const brokenPipe = Bun.spawn([cliExe, "driver", "list"], { cwd: project, env, stdout: "pipe", stderr: "pipe" });
  brokenPipe.stdout.cancel();
  const brokenPipeErr = await new Response(brokenPipe.stderr).text();
  const brokenPipeCode = await brokenPipe.exited;
  const brokenPipeOk = brokenPipeCode === 3 && brokenPipeErr.includes("cannot write stdout");
  console.log((brokenPipeOk ? "PASS " : "FAIL ") + "stdout write failure exits nonzero [exit=" + brokenPipeCode + "]");
  if (!brokenPipeOk) {
    failed++;
    console.log("  stderr: " + brokenPipeErr.trim());
  }
  const validOffset = await run(["log", "tail", "--since", "2026-01-01T00:00:00+08:00"]);
  const validOffsetData = validOffset.code === 0 ? JSON.parse(validOffset.out).data : null;
  const validOffsetOk = validOffsetData !== null && validOffsetData.since_ms === 1767196800000;
  console.log((validOffsetOk ? "PASS " : "FAIL ") + "log tail applies numeric UTC offset [exit=" + validOffset.code + "]");
  if (!validOffsetOk) {
    failed++;
    console.log("  stdout: " + validOffset.out.trim());
  }
  const invalidOffset = await run(["log", "tail", "--since", "2026-01-01T00:00:00+99:99"]);
  const invalidOffsetOk = invalidOffset.code === 3 && invalidOffset.out.includes("invalid --since timestamp");
  console.log((invalidOffsetOk ? "PASS " : "FAIL ") + "log tail rejects out-of-range UTC offset [exit=" + invalidOffset.code + "]");
  if (!invalidOffsetOk) {
    failed++;
    console.log("  stdout: " + invalidOffset.out.trim());
  }
} finally {
  rmSync(root, { recursive: true, force: true });
}
process.exit(failed === 0 ? 0 : 1);