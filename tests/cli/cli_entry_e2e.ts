import { copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { basename, join, resolve } from "node:path";

const exe = process.argv[2] ? resolve(process.argv[2]) : "";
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
delete env.GDA_CLI_CONTRACT;

const project = join(root, "project");
const data = join(project, ".gda");
const cliExe = join(data, "bin", basename(exe));
const registry = join(data, "instances");
const logsDir = join(data, "logs");
mkdirSync(join(data, "bin"), { recursive: true });
writeFileSync(join(project, "project.godot"), "config_version=5\n");
writeFileSync(join(data, "install.json"),
  JSON.stringify({ schema_version: 1, scope: "project", version: "dev", components: ["cli", "plugin"] }));
copyFileSync(exe, cliExe);

interface Result {
  code: number;
  out: string;
  err: string;
}

async function removeTree(target: string) {
  for (let attempt = 0; attempt < 8; ++attempt) {
    try {
      rmSync(target, { recursive: true, force: true });
      return;
    } catch (error: any) {
      const code = error?.code;
      if ((code === "EBUSY" || code === "EPERM" || code === "ENOTEMPTY") && attempt < 7) {
        await new Promise((done) => setTimeout(done, 40 * (attempt + 1)));
        continue;
      }
      throw error;
    }
  }
}

async function run(args: string[], extraEnv: Record<string, string> = {}, input = "",
                   cwd = project, exePath = cliExe): Promise<Result> {
  const proc = Bun.spawn([exePath, ...args], {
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

const ENVELOPE_KEYS = "command,data,error,meta,ok,schema_version,warnings";

function pureEnvelope(result: Result): any | null {
  try {
    const text = result.out.trim();
    if (!text || text.includes("\n")) return null;
    const doc = JSON.parse(text);
    if (Object.keys(doc).sort().join(",") !== ENVELOPE_KEYS) return null;
    if (doc.schema_version !== 1 || typeof doc.ok !== "boolean") return null;
    return doc;
  } catch {
    return null;
  }
}

function parsedData(result: Result, command: string): any | null {
  try {
    const doc = JSON.parse(result.out);
    if (result.code !== 0 || doc.ok !== true || doc.command !== command) return null;
    if (doc.data === null || doc.error !== null) return null;
    return doc.data;
  } catch {
    return null;
  }
}

function okData(result: Result, command: string): any | null {
  if (!pureEnvelope(result)) return null;
  return parsedData(result, command);
}

function programPayload(result: Result, command: string): any | null {
  const data = okData(result, command);
  if (!data || data.status !== "ok" || typeof data.payload !== "string") return null;
  try {
    return JSON.parse(data.payload);
  } catch {
    return null;
  }
}

function failureError(result: Result, code: number, errorCode: string): any | null {
  const doc = pureEnvelope(result);
  if (!doc || result.code !== code || doc.ok !== false) return null;
  if (doc.data !== null || doc.error?.code !== errorCode) return null;
  if (doc.error?.request_sent !== false || !result.err.includes("[gda]")) return null;
  return doc.error;
}

let failed = 0;
function report(name: string, ok: boolean, result?: Result) {
  console.log((ok ? "PASS " : "FAIL ") + name + (result ? " [exit=" + result.code + "]" : ""));
  if (!ok) {
    failed++;
    if (result) {
      console.log("  stdout: " + result.out.trim());
      console.log("  stderr: " + result.err.trim());
    }
  }
}

const catalog = {
  surface: "actions",
  protocol_version: 1,
  backend: "demo",
  backend_version: "demo-1.0",
  confirmation_default: "optional",
  sensitive_dimensions: ["resource", "script", "runtime_input"],
  extensions: { capabilities: { methods: [], features: [] } },
  actions: [
    {
      name: "NodeRead",
      description: "Read a scene node property or tree branch",
      read_only: true,
      confirmation: "optional",
      input_schema: { type: "object", properties: {}, additionalProperties: false },
      result_schema: { type: "object", properties: { value: { type: "string" } }, additionalProperties: false },
      dimensions: [
        {
          name: "node_property",
          description: "Property on a scene node",
          target_required: true,
          input_schema: {
            type: "object",
            properties: { property: { type: "string" } },
            required: ["property"],
            additionalProperties: false,
          },
        },
        {
          name: "node_tree",
          description: "Scene node subtree",
          target_required: false,
          input_schema: {
            type: "object",
            properties: { depth: { type: "integer", minimum: 0, maximum: 64 } },
            additionalProperties: false,
          },
        },
      ],
    },
    {
      name: "NodeWrite",
      description: "Write a scene node property",
      read_only: false,
      confirmation: "required",
      input_schema: { type: "object", properties: {}, additionalProperties: false },
      result_schema: { type: "object", properties: { applied: { type: "boolean" } }, additionalProperties: false },
      dimensions: [
        {
          name: "node_property",
          description: "Property on a scene node",
          target_required: true,
          input_schema: {
            type: "object",
            properties: { property: { type: "string" }, value: { type: "string" } },
            required: ["property", "value"],
            additionalProperties: false,
          },
        },
      ],
    },
    {
      name: "ResourceQuery",
      description: "Query a project resource",
      read_only: true,
      confirmation: "optional",
      input_schema: { type: "object", properties: {}, additionalProperties: false },
      result_schema: { type: "object", properties: { path: { type: "string" } }, additionalProperties: false },
      dimensions: [
        {
          name: "resource",
          description: "Resource path under res://",
          target_required: true,
          input_schema: { type: "object", properties: {}, additionalProperties: false },
        },
      ],
    },
    {
      name: "ScriptEval",
      description: "Evaluate an editor script expression",
      read_only: false,
      confirmation: "required",
      input_schema: { type: "object", properties: {}, additionalProperties: false },
      result_schema: { type: "object", properties: { value: { type: "string" } }, additionalProperties: false },
      dimensions: [
        {
          name: "script",
          description: "Script source",
          target_required: false,
          input_schema: {
            type: "object",
            properties: { code: { type: "string" } },
            required: ["code"],
            additionalProperties: false,
          },
        },
      ],
    },
  ],
  instance_id: "demo-1",
};

const splitFrames = (payload: Buffer): Buffer[] => {
  const out: Buffer[] = [];
  let offset = 0;
  while (offset + 4 <= payload.length) {
    const size = payload.readUInt32BE(offset);
    if (offset + 4 + size > payload.length) break;
    out.push(payload.subarray(offset + 4, offset + 4 + size));
    offset += 4 + size;
  }
  return out;
};

const sendFrame = (socket: any, value: unknown) => {
  const body = Buffer.from(JSON.stringify(value), "utf8");
  const header = Buffer.alloc(4);
  header.writeUInt32BE(body.length, 0);
  socket.write(Buffer.concat([header, body]));
};

function startBackend(initial: unknown) {
  let current = initial;
  const requests: any[] = [];
  const invocations: any[] = [];
  const server = Bun.listen({
    hostname: "127.0.0.1",
    port: 0,
    socket: {
      data(socket, buffer) {
        for (const frame of splitFrames(buffer)) {
          const message = JSON.parse(frame.toString("utf8"));
          requests.push(message);
          if (message.kind === "auth") {
            sendFrame(socket, { v: 1, kind: "auth_response", status: "ok" });
            continue;
          }
          if (message.method === "capabilities.get") {
            const value = typeof current === "string" ? current : JSON.stringify(current);
            sendFrame(socket, {
              v: 1,
              id: message.id,
              kind: "response",
              status: "ok",
              params: [{ key: "result", value }],
            });
          }
          if (message.method === "program.run") {
            const programText = message.params?.find((p: any) => p.key === "program")?.value || "{}";
            const program = JSON.parse(programText);
            invocations.push(program);
            const step = program.steps?.[0] || {};
            const payload = JSON.stringify({ ok: true, applied: true, action: step.action, dimension: step.dimension });
            sendFrame(socket, {
              v: 1,
              id: message.id,
              kind: "response",
              status: "ok",
              params: [{ key: "result", value: JSON.stringify({ status: "ok", payload }) }],
            });
          }
        }
      },
    },
  });
  return {
    port: server.port ?? 0,
    requests,
    invocations,
    setCatalog(value: unknown) { current = value; },
    stop() { server.stop(true); },
  };
}

const writeRegistrations = (records: Array<Record<string, unknown>>) => {
  writeFileSync(registry, records.map((record) => JSON.stringify(record)).join("\n") + "\n");
};

const snapshotTree = (dir: string): string => {
  if (!existsSync(dir)) return "";
  const lines: string[] = [];
  const walk = (current: string) => {
    for (const entry of readdirSync(current, { withFileTypes: true }).sort((a, b) => a.name.localeCompare(b.name))) {
      const full = join(current, entry.name);
      if (entry.isDirectory()) walk(full);
      else lines.push(full + "=" + readFileSync(full, "utf8"));
    }
  };
  walk(dir);
  return lines.join("\n");
};

try {
  const bareHelp = await run([], {}, "", root, exe);
  const bareData = okData(bareHelp, "help");
  report("no-argument top help describes three-stage protocol without install", !!bareData &&
    bareData.usage === "gda --backend <name> --instance <id> <action> [options]" &&
    Array.isArray(bareData.stages) && bareData.stages.length === 3 &&
    bareData.stages[0].includes("select backend and instance") &&
    bareData.stages[1].includes("discover action catalog") &&
    bareData.stages[2].includes("program.run") &&
    bareData.entry?.["--backend"]?.includes("backend identifier") &&
    bareData.entry?.["--instance"]?.includes("instance_id") &&
    bareData.entry?.["commands --format json"]?.includes("action catalog") &&
    bareData.entry?.["<action> --help"]?.includes("dimensions") &&
    typeof bareData.help === "string" && bareData.help.includes("--help") &&
    !JSON.stringify(bareData).includes('"get"') &&
    !JSON.stringify(bareData).includes('"driver"'), bareHelp);

  const help = await run(["--help"]);
  const helpData = okData(help, "help");
  report("--help returns the same stage entry and pure JSON envelope", !!helpData &&
    JSON.stringify(helpData) === JSON.stringify(bareData), help);

  const prettyHelp = await run(["--pretty"]);
  const prettyData = parsedData(prettyHelp, "help");
  report("--help --pretty formats multi-line JSON", !!prettyData &&
    prettyHelp.out.trim().includes("\n") &&
    JSON.stringify(prettyData) === JSON.stringify(bareData), prettyHelp);

  const version = await run(["--version"]);
  const versionData = okData(version, "--version");
  report("--version reports a version envelope", !!versionData &&
    typeof versionData.version === "string" && /^\d+\.\d+\.\d+/.test(versionData.version), version);

  const discoverHelp = await run(["discover"]);
  const discoverHelpData = okData(discoverHelp, "discover");
  report("gda discover without options prints the top-level three-stage entry", !!discoverHelpData &&
    JSON.stringify(discoverHelpData) === JSON.stringify(bareData), discoverHelp);

  const discoverStagedHelp = await run(["discover", "--help"]);
  const stagedHelpData = okData(discoverStagedHelp, "discover");
  report("gda discover --help enters staged help dispatch", !!stagedHelpData &&
    JSON.stringify(stagedHelpData) === JSON.stringify(bareData), discoverStagedHelp);

  const stagedPrettyHelp = await run(["discover", "--help", "--pretty"]);
  report("gda discover --help --pretty keeps staged help multi-line",
    !!parsedData(stagedPrettyHelp, "discover") && stagedPrettyHelp.out.trim().includes("\n") &&
    JSON.stringify(parsedData(stagedPrettyHelp, "discover")) === JSON.stringify(bareData), stagedPrettyHelp);

  const outside = await run(["discover", "--instances"], {}, "", root, exe);
  const outsideError = failureError(outside, 3, "USAGE_ERROR");
  report("executable outside .gda/bin is rejected with a project-install USAGE_ERROR", !!outsideError &&
    outsideError.message.includes("project-local .gda/bin/gda") &&
    outsideError.suggestion.includes("reinstall GDA") && outsideError.request_sent === false, outside);

  const brokenMarker = join(root, "broken-install");
  const brokenData = join(brokenMarker, ".gda");
  mkdirSync(join(brokenData, "bin"), { recursive: true });
  writeFileSync(join(brokenMarker, "project.godot"), "config_version=5\n");
  copyFileSync(exe, join(brokenData, "bin", basename(exe)));
  const invalidInstall = await run(["discover", "--instances"], {}, "", brokenMarker,
    join(brokenData, "bin", basename(exe)));
  const invalidInstallError = failureError(invalidInstall, 3, "USAGE_ERROR");
  report("project-local executable with missing install marker is rejected", !!invalidInstallError &&
    invalidInstallError.message.includes("invalid GDA project installation marker"), invalidInstall);

  const emptyInstances = await run(["discover", "--instances"]);
  report("empty registry lists no instances", !!okData(emptyInstances, "discover") &&
    JSON.stringify(okData(emptyInstances, "discover").instances) === "[]", emptyInstances);

  const noInstances = await run(["discover", "--format", "json"]);
  const noInstancesError = failureError(noInstances, 2, "TRANSPORT_FAILURE");
  report("discovery without an instance exits 2 with a transport envelope", !!noInstancesError &&
    noInstancesError.message === "no matching live instance registered" &&
    noInstancesError.error_code === 8 && noInstancesError.step === 1 &&
    noInstancesError.field_path === "instance" &&
    noInstancesError.suggestion === "run gda discover --instances or register an instance" &&
    !noInstancesError.suggestion.includes("gda driver status"), noInstances);

  const noInstancesCommands = await run(["commands", "--format", "json"]);
  const noCommandsError = failureError(noInstancesCommands, 2, "TRANSPORT_FAILURE");
  report("commands --format json requires a live instance", !!noCommandsError &&
    noCommandsError.field_path === "instance", noInstancesCommands);

  const envPolluted = await run(["discover", "--instances"], { GDA_BACKEND: "blender", GDA_CLI_HOME: root });
  report("legacy environment variables do not alter the discovery surface",
    !!okData(envPolluted, "discover") &&
    JSON.stringify(okData(envPolluted, "discover")) === JSON.stringify(okData(emptyInstances, "discover")),
    envPolluted);

  const privatePath = "C:/Users/jesspig/private/secret-project";
  rmSync(registry, { recursive: true, force: true });
  mkdirSync(registry, { recursive: true });
  writeFileSync(join(registry, "plugin-dir-1.json"),
    JSON.stringify({ instance_id: "plugin-dir-1", pid: 999999, project_path: privatePath,
      started_at: 1798590530713, version: "0.4.4-dev",
      endpoints: { ipc: { host: "127.0.0.1", port: 65533, token: "gda_token_dir_secret",
        protocol: "gcp-native", framing: "length-prefixed-json", auth: "token", version: 1 } } }));
  const dirRegistry = await run(["discover", "--instances"]);
  const dirData = okData(dirRegistry, "discover");
  report("instances directory falls back to redacted plugin registrations",
    !!dirData && dirData.instances.length === 1 &&
    dirData.instances[0].instance_id === "plugin-dir-1" &&
    dirData.instances[0].stale === true &&
    dirData.instances[0].project === "REDACTED_PATH" &&
    !dirRegistry.out.includes("secret-project") && !dirRegistry.out.includes("gda_token_dir_secret"), dirRegistry);
  rmSync(registry, { recursive: true, force: true });
  writeRegistrations([]);
  writeRegistrations([
    { instance_id: "loop-1", backend: "godot", host: "127.0.0.1", port: 65531, project: privatePath,
      updated_at: "2026-12-31T08:00:00Z" },
    { instance_id: "v6-1", backend: "godot", host: "::1", port: 65532, project: privatePath,
      updated_at: "2026-12-31T08:01:00Z", stale: true },
  ]);
  const listed = await run(["discover", "--instances"]);
  const listedData = okData(listed, "discover");
  report("discover --instances accepts loopback hosts and redacts project paths", !!listedData &&
    listedData.instances.length === 2 &&
    listedData.instances[0].instance_id === "loop-1" && listedData.instances[0].host === "127.0.0.1" &&
    listedData.instances[0].stale === false &&
    listedData.instances[1].instance_id === "v6-1" && listedData.instances[1].host === "::1" &&
    listedData.instances[1].stale === true &&
    listedData.instances.every((item: any) => item.project === "REDACTED_PATH") &&
    !listed.out.includes("secret-project"), listed);

  const pruned = await run(["discover", "--prune-stale"]);
  const prunedData = okData(pruned, "discover");
  const afterPrune = await run(["discover", "--instances"]);
  report("discover --prune-stale removes unreachable registrations", !!prunedData &&
    prunedData.pruned === 2 && !pruned.out.includes("secret-project") &&
    !!okData(afterPrune, "discover") && okData(afterPrune, "discover").instances.length === 0, pruned);

  const livePruneBackend = startBackend(null);
  try {
    writeRegistrations([
      { instance_id: "live-1", backend: "godot", host: "127.0.0.1", port: livePruneBackend.port,
        project: privatePath, updated_at: "2026-12-31T08:00:00Z" },
      { instance_id: "dead-1", backend: "godot", host: "127.0.0.1", port: 65531,
        project: privatePath, updated_at: "2026-12-31T08:00:00Z", stale: true },
    ]);
    const pruneLive = await run(["discover", "--prune-stale"]);
    const pruneLiveData = okData(pruneLive, "discover");
    const keptAfterPrune = okData(await run(["discover", "--instances"]), "discover");
    report("discover --prune-stale keeps reachable registrations and removes only dead ones",
      !!pruneLiveData && pruneLiveData.pruned === 1 && !!keptAfterPrune &&
      keptAfterPrune.instances.length === 1 && keptAfterPrune.instances[0].instance_id === "live-1" &&
      keptAfterPrune.instances[0].stale === false &&
      keptAfterPrune.instances[0].port === livePruneBackend.port, pruneLive);
  } finally {
    livePruneBackend.stop();
  }

  try {
    const v6Listener = Bun.listen({ hostname: "::1", port: 0, socket: { data() {} } });
    try {
      writeRegistrations([
        { instance_id: "v6-live", backend: "godot", host: "::1", port: v6Listener.port ?? 0,
          project: privatePath, updated_at: "2026-12-31T08:00:00Z" },
      ]);
      const v6Prune = await run(["discover", "--prune-stale"]);
      const v6PruneData = okData(v6Prune, "discover");
      const v6Kept = okData(await run(["discover", "--instances"]), "discover");
      report("discover --prune-stale keeps a reachable ::1 registration", !!v6PruneData &&
        v6PruneData.pruned === 0 && !!v6Kept && v6Kept.instances.length === 1 &&
        v6Kept.instances[0].host === "::1" && v6Kept.instances[0].stale === false, v6Prune);
    } finally {
      v6Listener.stop(true);
    }
  } catch {
  }

  writeRegistrations([
    { instance_id: "a-1", backend: "godot", host: "127.0.0.1", port: 65531, project: privatePath,
      updated_at: "2026-12-31T08:00:00Z" },
    { instance_id: "b-1", backend: "demo", host: "127.0.0.1", port: 65532, project: privatePath,
      updated_at: "2026-12-31T08:00:00Z" },
  ]);
  const ambiguous = await run(["discover", "--format", "json"]);
  const ambiguousError = failureError(ambiguous, 2, "TRANSPORT_FAILURE");
  report("ambiguous backends require explicit --backend", !!ambiguousError &&
    ambiguousError.message.includes("multiple backends registered") &&
    ambiguousError.field_path === "backend" && ambiguousError.error_code === 8, ambiguous);

  const invalidBackend = await run(["discover", "--format", "json", "--backend", "BAD_UPPER"]);
  const invalidBackendError = failureError(invalidBackend, 2, "TRANSPORT_FAILURE");
  report("invalid --backend is rejected at stage 1", !!invalidBackendError &&
    invalidBackendError.message === "invalid --backend" && invalidBackendError.field_path === "backend",
    invalidBackend);

  const missingInstance = await run(["discover", "--format", "json", "--instance", "no-such-instance"]);
  const missingInstanceError = failureError(missingInstance, 2, "TRANSPORT_FAILURE");
  report("unknown --instance is rejected at stage 1", !!missingInstanceError &&
    missingInstanceError.message === "no matching live instance registered" &&
    missingInstanceError.field_path === "instance", missingInstance);

  writeRegistrations([
    { instance_id: "remote-1", backend: "godot", host: "192.168.1.2", port: 12345, project: privatePath,
      updated_at: "2026-12-31T08:00:00Z" },
  ]);
  for (const args of [["discover", "--instances"], ["discover", "--prune-stale"], ["discover", "--format", "json"]]) {
    const r = await run(args);
    const err = failureError(r, 3, "USAGE_ERROR");
    report("non-loopback registration rejected: " + args.slice(1).join(" "), !!err &&
      err.message === "invalid registration record" && err.suggestion.includes(".gda/instances"), r);
  }

  const usageCases: Array<[string, string[]]> = [
    ["unsupported discover format", ["discover", "--format", "text"]],
    ["unknown discover option", ["discover", "--bogus"]],
    ["missing discover option value", ["discover", "--format"]],
    ["empty fields projection", ["discover", "--instances", "--fields", ","]],
  ];
  for (const [name, argv] of usageCases) {
    const r = await run(argv);
    report(name + " exits 3 with a usage envelope", !!failureError(r, 3, "USAGE_ERROR"), r);
  }

  const liveRoot = join(root, "live");
  const liveProject = join(liveRoot, "project");
  const liveData = join(liveProject, ".gda");
  const liveCli = join(liveData, "bin", basename(exe));
  mkdirSync(join(liveData, "bin"), { recursive: true });
  writeFileSync(join(liveProject, "project.godot"), "config_version=5\n");
  writeFileSync(join(liveData, "install.json"),
    JSON.stringify({ schema_version: 1, scope: "project", version: "dev", components: ["cli", "plugin"] }));
  copyFileSync(exe, liveCli);
  const backend = startBackend({ ...catalog });
  const updatedAt = "2026-12-31T08:00:00Z";
  const secretToken = "gda_token_example_secret_value";
  writeFileSync(join(liveData, "instances"),
    JSON.stringify({ instance_id: "demo-1", backend: "demo", host: "127.0.0.1", port: backend.port,
      project: privatePath, updated_at: updatedAt }) + "\n");
  const liveRun = (args: string[], extraEnv: Record<string, string> = {}, input = "") =>
    run(args, extraEnv, input, liveProject, liveCli);

  try {
    const liveCatalog = await liveRun(["discover", "--format", "json", "--backend", "demo"], { GDA_BACKEND: "blender" });
    const liveDataRoot = okData(liveCatalog, "discover");
    report("stage 2 discovery returns the backend self-reported action catalog root", !!liveDataRoot &&
      liveDataRoot.surface === "actions" && liveDataRoot.protocol_version === 1 &&
      liveDataRoot.backend === "demo" && liveDataRoot.backend_version === "demo-1.0" &&
      liveDataRoot.confirmation_default === "optional" &&
      Array.isArray(liveDataRoot.sensitive_dimensions) &&
      liveDataRoot.sensitive_dimensions.includes("resource") &&
      liveDataRoot.sensitive_dimensions.includes("script") &&
      liveDataRoot.sensitive_dimensions.includes("runtime_input") &&
      typeof liveDataRoot.cli_version === "string" && liveDataRoot.cli_version.length > 0 &&
      liveDataRoot.instance_id === "demo-1" &&
      Array.isArray(liveDataRoot.actions) && liveDataRoot.actions.length === catalog.actions.length &&
      liveDataRoot.actions[0].name === "NodeRead" && liveDataRoot.actions[1].name === "NodeWrite", liveCatalog);

    const commandsJson = await liveRun(["commands", "--format", "json"]);
    const commandsData = okData(commandsJson, "discover");
    report("commands --format json exposes the current instance catalog root", !!commandsData &&
      JSON.stringify(commandsData) === JSON.stringify(liveDataRoot), commandsJson);

    const byInstance = await liveRun(["discover", "--format", "json", "--instance", "demo-1"]);
    report("discover --instance selects the catalog by registered instance_id",
      !!okData(byInstance, "discover") &&
      JSON.stringify(okData(byInstance, "discover")) === JSON.stringify(liveDataRoot), byInstance);

    const capabilities = backend.requests.filter((msg) => msg.method === "capabilities.get");
    report("capabilities.get asks for the actions surface with protocol version 1",
      capabilities.length >= 3 && capabilities.every((msg) =>
        msg.instance_id === "demo-1" &&
        msg.params?.some((p: any) => p.key === "surface" && p.value === "actions") &&
        msg.params?.some((p: any) => p.key === "protocol_version" && p.value === "1")));

    const writeHelp = await liveRun(["discover", "--format", "json", "--action", "NodeWrite"]);
    const writeHelpData = okData(writeHelp, "discover");
    report("action help derives the confirmation gate and required dimensions from the catalog",
      !!writeHelpData && writeHelpData.action === "NodeWrite" && writeHelpData.confirmation === true &&
      JSON.stringify(writeHelpData.next_required) === '["--confirm","--node_property"]' &&
      writeHelpData.dimensions.length === 1 &&
      writeHelpData.dimensions[0].name === "node_property" &&
      writeHelpData.dimensions[0].target_required === true &&
      writeHelpData.dimensions[0].input_schema.required.join(",") === "property,value", writeHelp);

    const readHelp = await liveRun(["discover", "--format", "json", "--action", "NodeRead"]);
    const readHelpData = okData(readHelp, "discover");
    report("read-only action help has no --confirm requirement", !!readHelpData &&
      readHelpData.action === "NodeRead" && readHelpData.confirmation === false &&
      JSON.stringify(readHelpData.next_required) === '["--node_property","--node_tree"]' &&
      readHelpData.dimensions.length === 2, readHelp);

    const shortWriteHelp = await liveRun(["NodeWrite", "--help"]);
    report("gda <action> --help dispatches directory-driven action help",
      !!okData(shortWriteHelp, "discover") &&
      JSON.stringify(okData(shortWriteHelp, "discover")) === JSON.stringify(writeHelpData), shortWriteHelp);

    const shortReadHelp = await liveRun(["NodeRead", "--help", "--backend", "demo", "--instance", "demo-1"]);
    report("gda <action> --help honors inline --backend and --instance selection",
      !!okData(shortReadHelp, "discover") &&
      JSON.stringify(okData(shortReadHelp, "discover")) === JSON.stringify(readHelpData), shortReadHelp);

    let allActionsConsistent = true;
    for (const action of catalog.actions) {
      const r = await liveRun(["discover", "--format", "json", "--action", action.name]);
      const d = okData(r, "discover");
      if (!d || d.action !== action.name || d.confirmation !== (action.confirmation === "required")) {
        allActionsConsistent = false;
        break;
      }
      const needsConfirm = action.confirmation === "required";
      if ((d.next_required[0] === "--confirm") !== needsConfirm ||
          d.dimensions.length !== action.dimensions.length) {
        allActionsConsistent = false;
        break;
      }
    }
    report("every catalog action exposes a consistent confirmation gate and dimension list", allActionsConsistent);

    const select = ["--backend", "demo", "--instance", "demo-1"];
    const writeArgs = '{"property":"visible","value":"false"}';
    const writeStep = ["NodeWrite", ...select, "--node_property", ".", "--args", writeArgs];

    const unconfirmed = await liveRun(writeStep);
    const unconfirmedError = failureError(unconfirmed, 4, "CONFIRMATION_REQUIRED");
    report("unconfirmed catalog write exits 4 with CONFIRMATION_REQUIRED and no request",
      !!unconfirmedError && unconfirmedError.error_code === 13 &&
      unconfirmedError.suggestion.includes("--confirm") && backend.invocations.length === 0, unconfirmed);

    const confirmed = await liveRun([...writeStep, "--confirm"]);
    const confirmedData = programPayload(confirmed, "NodeWrite");
    const firstInvocation = backend.invocations[0];
    report("confirmed catalog write sends one program.run step and reports success",
      !!confirmedData && confirmedData.ok === true && confirmedData.applied === true &&
      confirmedData.action === "NodeWrite" && confirmedData.dimension === "node_property" &&
      backend.invocations.length === 1 && firstInvocation?.v === 1 &&
      firstInvocation?.backend === "demo" && firstInvocation?.steps?.length === 1 &&
      firstInvocation.steps[0].action === "NodeWrite" &&
      firstInvocation.steps[0].dimension === "node_property" &&
      firstInvocation.steps[0].target === "." &&
      firstInvocation.steps[0].confirm === true &&
      JSON.stringify(firstInvocation.steps[0].args) === writeArgs, confirmed);

    const readCall = await liveRun(["NodeRead", ...select, "--node_property", ".",
      "--args", '{"property":"name"}']);
    const readCallData = programPayload(readCall, "NodeRead");
    const readInvocation = backend.invocations[1];
    report("read-only catalog action invokes program.run without confirmation",
      !!readCallData && readCallData.ok === true &&
      readCallData.action === "NodeRead" && readCallData.dimension === "node_property" &&
      backend.invocations.length === 2 &&
      readInvocation?.steps?.[0]?.action === "NodeRead" &&
      readInvocation.steps[0].dimension === "node_property" &&
      readInvocation.steps[0].confirm === false, readCall);

    const unknownAction = await liveRun(["NotAnAction", ...select, "--node_property", "."]);
    const unknownActionError = failureError(unknownAction, 3, "USAGE_ERROR");
    report("unknown action exits 3 with catalog error_code 21 and no write",
      !!unknownActionError && unknownActionError.error_code === 21 &&
      unknownActionError.request_sent === false && backend.invocations.length === 2, unknownAction);

    const unknownDimension = await liveRun(["NodeWrite", ...select, "--bogus_dim", ".",
      "--args", writeArgs, "--confirm"]);
    const unknownDimensionError = failureError(unknownDimension, 3, "USAGE_ERROR");
    report("unknown dimension exits 3 with catalog error_code 22 and no write",
      !!unknownDimensionError && unknownDimensionError.error_code === 22 &&
      unknownDimensionError.message === "unknown dimension: bogus_dim" &&
      backend.invocations.length === 2, unknownDimension);

    const outsideCatalog = await liveRun(["NodeWrite", ...select, "--node_property", ".",
      "--args", '{"property":"visible","value":"false","extra":1}', "--confirm"]);
    const outsideCatalogError = failureError(outsideCatalog, 3, "USAGE_ERROR");
    report("out-of-catalog argument exits 3 with catalog error_code 23 and no write",
      !!outsideCatalogError && outsideCatalogError.error_code === 23 &&
      outsideCatalogError.message === "unexpected argument: extra" &&
      backend.invocations.length === 2, outsideCatalog);

    const missingRequired = await liveRun(["NodeWrite", ...select, "--node_property", ".",
      "--args", '{"property":"visible"}', "--confirm"]);
    const missingRequiredError = failureError(missingRequired, 3, "USAGE_ERROR");
    report("missing input_schema required argument exits 3 with catalog error_code 23",
      !!missingRequiredError && missingRequiredError.error_code === 23 &&
      missingRequiredError.message === "missing required argument: value" &&
      backend.invocations.length === 2, missingRequired);

    const missingTarget = await liveRun(["NodeWrite", ...select, "--node_property=",
      "--args", writeArgs, "--confirm"]);
    const missingTargetError = failureError(missingTarget, 3, "USAGE_ERROR");
    report("missing target_required target exits 3 with catalog error_code 23",
      !!missingTargetError && missingTargetError.error_code === 23 &&
      missingTargetError.message === "target is required for dimension node_property" &&
      backend.invocations.length === 2, missingTarget);

    const noDimensionsAction: Record<string, unknown> = { ...catalog.actions[1] };
    delete noDimensionsAction.dimensions;
    backend.setCatalog({ ...catalog, actions: [noDimensionsAction] });
    const noDimensions = await liveRun(["NodeWrite", ...select, "--node_property", ".",
      "--args", writeArgs, "--confirm"]);
    const noDimensionsError = failureError(noDimensions, 3, "USAGE_ERROR");
    report("action without dimensions key exits 3 with catalog error_code 22 and no write",
      !!noDimensionsError && noDimensionsError.error_code === 22 &&
      noDimensionsError.message === "action has no dimensions: NodeWrite" &&
      backend.invocations.length === 2, noDimensions);
    backend.setCatalog({ ...catalog });

    const dryRunLogsBefore = snapshotTree(join(liveData, "logs"));
    const dryRunConfirmed = await liveRun([...writeStep, "--confirm", "--dry-run"]);
    const dryRunData = okData(dryRunConfirmed, "NodeWrite");
    report("confirmed --dry-run validates without sending program.run or writing logs",
      !!dryRunData && dryRunData.dry_run === true && dryRunData.action === "NodeWrite" &&
      dryRunData.dimension === "node_property" && dryRunData.confirmation === "granted" &&
      backend.invocations.length === 2 && snapshotTree(join(liveData, "logs")) === dryRunLogsBefore,
      dryRunConfirmed);

    const dryRunUnconfirmed = await liveRun([...writeStep, "--dry-run"]);
    report("--dry-run does not bypass the confirmation gate",
      !!failureError(dryRunUnconfirmed, 4, "CONFIRMATION_REQUIRED") &&
      backend.invocations.length === 2 && snapshotTree(join(liveData, "logs")) === dryRunLogsBefore,
      dryRunUnconfirmed);

    writeFileSync(join(liveProject, "args.json"), writeArgs);
    const fromFile = await liveRun(["NodeWrite", ...select, "--node_property", ".",
      "--args-file", "args.json", "--confirm"]);
    report("--args-file reads a JSON object from disk",
      !!okData(fromFile, "NodeWrite") && backend.invocations.length === 3 &&
      JSON.stringify(backend.invocations[2].steps[0].args) === writeArgs, fromFile);

    const fromStdin = await liveRun(["NodeWrite", ...select, "--node_property", ".",
      "--args-file", "-", "--confirm"], {}, writeArgs);
    report("--args-file - reads a JSON object from standard input",
      !!okData(fromStdin, "NodeWrite") && backend.invocations.length === 4 &&
      JSON.stringify(backend.invocations[3].steps[0].args) === writeArgs, fromStdin);

    for (const [name, args] of [
      ["get", ["get", "--scene", ".", "--property", "name"]],
      ["set", ["set", "--scene", ".", "--property", "visible", "--value", "true", "--confirm"]],
    ] as Array<[string, string[]]>) {
      const legacy = await liveRun(args);
      const legacyError = failureError(legacy, 3, "USAGE_ERROR");
      report("legacy v1 " + name + " is rejected as unknown action without writing",
        !!legacyError && legacyError.error_code === 21 &&
        legacyError.message === "unknown action: " + name &&
        backend.invocations.length === 4, legacy);
    }

    const badAction = await liveRun(["discover", "--format", "json", "--action", "NotAnAction"]);
    const badActionError = failureError(badAction, 3, "USAGE_ERROR");
    report("unknown action exits 3 with a discovery suggestion", !!badActionError &&
      badActionError.message === "unknown action: NotAnAction" &&
      badActionError.suggestion === "run gda discover --format json", badAction);

    const projected = await liveRun(["commands", "--format", "json", "--fields", "surface,cli_version"]);
    const projectedData = okData(projected, "discover");
    report("field projection keeps only requested catalog root keys", !!projectedData &&
      Object.keys(projectedData).sort().join(",") === "cli_version,surface", projected);

    const prettyCatalog = await liveRun(["discover", "--format", "json", "--pretty"]);
    const prettyCatalogData = parsedData(prettyCatalog, "discover");
    report("pretty catalog spans lines and stays valid JSON", !!prettyCatalogData &&
      prettyCatalog.out.trim().includes("\n") &&
      JSON.stringify(prettyCatalogData) === JSON.stringify(liveDataRoot), prettyCatalog);

    backend.setCatalog({ ...catalog, protocol_version: 2 });
    const badVersion = await liveRun(["discover", "--format", "json"]);
    const badVersionError = failureError(badVersion, 2, "TRANSPORT_FAILURE");
    report("catalog protocol_version mismatch exits 2 with error_code 24", !!badVersionError &&
      badVersionError.error_code === 24 && badVersionError.field_path === "protocol_version", badVersion);

    backend.setCatalog({ ...catalog, instance_id: "other-1" });
    const badGeneration = await liveRun(["discover", "--format", "json"]);
    const badGenerationError = failureError(badGeneration, 2, "TRANSPORT_FAILURE");
    report("catalog instance_id generation mismatch exits 2 with error_code 24", !!badGenerationError &&
      badGenerationError.error_code === 24 && badGenerationError.field_path === "instance_id", badGeneration);

    backend.setCatalog("[]");
    const badCatalog = await liveRun(["discover", "--format", "json"]);
    const badCatalogError = failureError(badCatalog, 3, "USAGE_ERROR");
    report("non-object catalog exits 3 with error_code 23", !!badCatalogError &&
      badCatalogError.error_code === 23 && badCatalogError.field_path === "catalog", badCatalog);

    backend.setCatalog({ ...catalog });
    await liveRun(["discover", "--format", "json", "--action", "NodeWrite"]);
    const segment = join(liveData, "logs",
      "demo-1-" + updatedAt.replace(/:/g, "_") + ".jsonl");
    const logText = existsSync(segment) ? readFileSync(segment, "utf8").trim() : "";
    const logLines = logText ? logText.split("\n") : [];
    const logOk = logLines.length > 0 && logLines.every((line) => {
      try {
        const entry = JSON.parse(line);
        return entry.instance_id === "demo-1" && entry.backend === "demo" && entry.level === "info" &&
          typeof entry.message === "string" &&
          (entry.message.startsWith("capabilities.get instance=demo-1 backend=demo traceparent=") ||
           entry.message.startsWith("program.run action=")) &&
          /^00-[0-9a-f]{32}-[0-9a-f]{16}-01$/.test(entry.traceparent || "");
      } catch {
        return false;
      }
    });
    report("discovery and invocation append redacted segmented logs with traceparent", logOk &&
      logLines.some((line) => line.includes("program.run action=NodeWrite traceparent=")) &&
      !logText.includes(privatePath) && !logText.includes(secretToken) &&
      !liveCatalog.out.includes(secretToken), { code: 0, out: logText, err: "" });

    backend.stop();
    const transport = await liveRun(["discover", "--format", "json"]);
    const transportError = failureError(transport, 2, "TRANSPORT_FAILURE");
    report("unreachable capabilities.get endpoint exits 2 at step 2", !!transportError &&
      transportError.error_code === 8 && transportError.step === 2 &&
      transportError.field_path === "capabilities.get" &&
      !(transport.out + transport.err).toLowerCase().includes("stack overflow"), transport);
  } finally {
    backend.stop();
    await removeTree(liveRoot);
  }

  const contractServerExe = process.argv[3] ? resolve(process.argv[3]) : "";
  if (contractServerExe && existsSync(contractServerExe)) {
    const fixtures = join(import.meta.dir, "..", "contract", "fixtures");
    const server = Bun.spawn([contractServerExe, fixtures, "ok"], {
      cwd: resolve("."), stdout: "pipe", stderr: "pipe",
    });
    try {
      const reader = server.stdout.getReader();
      const first = await reader.read();
      reader.releaseLock();
      const banner = first.value ? new TextDecoder().decode(first.value) : "";
      const port = Number(/port=(\d+)/.exec(banner)?.[1]);
      if (!(port > 0)) throw new Error("contract server did not report a port: " + banner);
      const contractProject = join(root, "contract-project");
      const contractData = join(contractProject, ".gda");
      const contractCli = join(contractData, "bin", basename(exe));
      mkdirSync(join(contractData, "bin"), { recursive: true });
      writeFileSync(join(contractProject, "project.godot"), "config_version=5\n");
      writeFileSync(join(contractData, "install.json"),
        JSON.stringify({ schema_version: 1, scope: "project", version: "dev", components: ["cli", "plugin"] }));
      copyFileSync(exe, contractCli);
      writeFileSync(join(contractData, "instances"),
        JSON.stringify({ instance_id: "gda-test-contract", backend: "godot", host: "127.0.0.1", port,
          project: privatePath, updated_at: "2026-12-31T08:00:00Z" }) + "\n");
      const contractRun = await run(["discover", "--format", "json", "--backend", "godot",
        "--instance", "gda-test-contract"], {}, "", contractProject, contractCli);
      const contractError = failureError(contractRun, 2, "TRANSPORT_FAILURE");
      report("authenticated contract server without capabilities.get fails as a stage 2 transport error",
        !!contractError && contractError.error_code === 8 && contractError.step === 2 &&
        contractError.field_path === "capabilities.get" &&
        !(contractRun.out + contractRun.err).includes("terminate called"), contractRun);
    } finally {
      server.kill();
      await server.exited;
    }
  }

  const internalContract = await run(["commands", "--json"], { GDA_CLI_CONTRACT: "1" });
  const contractEnvelope = okData(internalContract, "commands");
  const contractBlock = contractEnvelope?.contract;
  report("internal static contract freezes six exit states and catalog error mappings",
    !!contractBlock &&
    contractBlock.exit_codes?.success === 0 && contractBlock.exit_codes?.tool_failure === 1 &&
    contractBlock.exit_codes?.transport_failure === 2 && contractBlock.exit_codes?.usage_error === 3 &&
    contractBlock.exit_codes?.confirmation_required === 4 && contractBlock.exit_codes?.interrupted === 130 &&
    contractBlock.gcp_exit_codes?.["21"] === 3 && contractBlock.gcp_exit_codes?.["22"] === 3 &&
    contractBlock.gcp_exit_codes?.["23"] === 3 && contractBlock.gcp_exit_codes?.["24"] === 2,
    internalContract);

  const brokenPipe = Bun.spawn([cliExe, "--help"], { cwd: project, env, stdout: "pipe", stderr: "pipe" });
  brokenPipe.stdout.cancel();
  const brokenPipeErr = await new Response(brokenPipe.stderr).text();
  const brokenPipeCode = await brokenPipe.exited;
  report("stdout write failure exits nonzero with a stderr diagnostic",
    brokenPipeCode === 3 && brokenPipeErr.includes("cannot write stdout"),
    { code: brokenPipeCode, out: "", err: brokenPipeErr.trim() });
} finally {
  await removeTree(root);
}
process.exit(failed === 0 ? 0 : 1);
