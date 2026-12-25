import { appendFileSync, copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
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
  const logHelpOk = logHelp.code === 0 && JSON.stringify(JSON.parse(logHelp.out).data.usage).includes("gda log tail");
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
  const partialFirst = await run(["log", "tail", "--source", "editor", "--cursor",
    acrossData === null ? "" : acrossData.cursors.editor]);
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
} finally {
  rmSync(root, { recursive: true, force: true });
}
process.exit(failed === 0 ? 0 : 1);