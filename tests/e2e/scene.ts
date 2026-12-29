import assert from "node:assert/strict";
import { copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, join, relative, resolve } from "node:path";
import { generateGdextension, GDEXTENSION_NAME } from "../../devtools/lib/gdextension";

const [godot, buildDir = "build/debug"] = process.argv.slice(2);
assert(godot, "bun tests/e2e/scene.ts <godot> [build/debug] [--managed]");
const build = resolve(buildDir);
const cli = join(build, process.platform === "win32" ? "gda.exe" : "gda");
const library = process.platform === "win32" ? "game-develop-autopilot.dll" :
  `libgame-develop-autopilot.${process.platform === "darwin" ? "dylib" : "so"}`;
mkdirSync(".handoff", { recursive: true });
if (!existsSync(".handoff/.gitignore")) {
  try { writeFileSync(".handoff/.gitignore", "*\n", { flag: "wx" }); }
  catch (error) { if ((error as NodeJS.ErrnoException).code !== "EEXIST") throw error; }
}
assert.equal(readFileSync(".handoff/.gitignore", "utf8").trim(), "*");
const evidence = resolve(".handoff/evidence");
mkdirSync(evidence, { recursive: true });
const run = mkdtempSync(join(evidence, "scene-"));
console.log("fixture", relative(process.cwd(), run));
const project = join(run, "fixture");
const addon = join(project, "addons/game-develop-autopilot");
const env: Record<string, string> = { ...process.env as Record<string, string>, GDA_FORCE_HEADLESS: "1",
  GDA_HOME: join(run, "home"), HOME: join(run, "home"), USERPROFILE: join(run, "home"),
  TMPDIR: join(run, "tmp"), TEMP: join(run, "tmp"), TMP: join(run, "tmp"),
  APPDATA: join(run, "app"), LOCALAPPDATA: join(run, "local"), XDG_DATA_HOME: join(run, "data"),
  XDG_CONFIG_HOME: join(run, "config"), XDG_CACHE_HOME: join(run, "cache") };
for (const dir of [project, env.GDA_HOME, env.TMPDIR, env.APPDATA, env.LOCALAPPDATA,
  env.XDG_DATA_HOME, env.XDG_CONFIG_HOME, env.XDG_CACHE_HOME]) {
  mkdirSync(dir, { recursive: true });
}
const managed = process.argv.includes("--managed");
const main = join(project, "Main.tscn");
writeFileSync(join(project, "project.godot"), [
  "config_version=5", "[application]", 'config/name="NativeComposition"', 'run/main_scene="res://Main.tscn"',
  ...(managed ? ["[dotnet]", 'project/assembly_name="NativeComposition"'] : []),
  "[rendering]", 'renderer/rendering_method="gl_compatibility"', "",
].join("\n"));
writeFileSync(main, ['[gd_scene format=3]', '[node name="Main" type="Node2D"]', ""].join("\n"));
const imported = Bun.spawnSync([godot, "--headless", "--import", "--path", project,
  "--log-file", join(run, "import.log")], { env, timeout: 60000 });
assert.equal(imported.exitCode, 0, imported.stderr.toString());
if (managed) {
  mkdirSync(addon, { recursive: true });
  for (const name of ["BridgeCall", "BridgeConvert", "BridgeEvents", "BridgeGetSet", "GdaCSharpBridge", "GdaCSharpRuntime"]) {
    copyFileSync(`csharp_bridge/${name}.cs`, join(addon, `${name}.cs`));
  }
  const rawPackages = join(dirname(resolve(godot)), "GodotSharp/Tools/nupkgs");
  const packages = rawPackages.replaceAll("&", "&amp;").replaceAll("<", "&lt;")
    .replaceAll(">", "&gt;").replaceAll('"', "&quot;").replaceAll("'", "&apos;");
  writeFileSync(join(project, "NuGet.Config"),
    `<configuration><packageSources><clear/><add key="Godot" value="${packages}"/></packageSources></configuration>`);
  writeFileSync(join(project, "NativeComposition.csproj"), [
    '<Project Sdk="Godot.NET.Sdk/4.8.0">',
    "<PropertyGroup><TargetFramework>net10.0</TargetFramework><NuGetAudit>false</NuGetAudit></PropertyGroup>",
    "</Project>",
  ].join("\n"));
  writeFileSync(join(project, "Probe.cs"), [
    "using Godot;", "[Tool] public partial class Probe : Node2D {",
    "  [Export] public int Health { get; set; } = 20;",
    "  public int Heal(int amount) => Health += amount;", "}",
  ].join("\n"));
  writeFileSync(main, ['[gd_scene format=3]', '[ext_resource type="Script" path="res://Probe.cs" id="1"]',
    '[node name="Main" type="Node2D"]', 'script = ExtResource("1")', ""].join("\n"));
  Object.assign(env, { DOTNET_CLI_HOME: run, NUGET_PACKAGES: join(run, "packages"),
    DOTNET_CLI_TELEMETRY_OPTOUT: "1", TEMP: run, TMP: run });
  const compile = Bun.spawnSync([process.env.DOTNET_EXE ?? "dotnet", "build", "NativeComposition.csproj", "--disable-build-servers"], {
    cwd: project, timeout: 90000, env,
  });
  assert.equal(compile.exitCode, 0, compile.stdout.toString() + compile.stderr.toString());
}

generateGdextension(addon);
copyFileSync(join(build, library), join(addon, library));
const digest = (path: string) => new Bun.CryptoHasher("sha256").update(readFileSync(path)).digest("hex");
assert.equal(digest(join(build, library)), digest(join(addon, library)));
console.log("sha256", { cli: digest(cli), plugin: digest(join(addon, library)) });
writeFileSync(join(project, ".godot/extension_list.cfg"), `res://addons/game-develop-autopilot/${GDEXTENSION_NAME}\n`);

type Step = string[];
const json = (value: unknown) => JSON.stringify(value);
const globals = ["--project", project, "--backend", "godot"];
const get = (node: string, property: string) => ["get", "--scene", node, "--property", property];
const set = (node: string, value: boolean) => ["set", "--scene", node, "--property", "visible", "--value", json(value), "--confirm"];
const tree = ["tree", "--scene", "."];
const members = ["get", "--group", "actors", "--property", "name"];
const resource = ["resource", "--resource", "res://Main.tscn", "--confirm"];
const script = ["exec", "--scene", "Actor", "--args", json({ code: "return [str(root.name), str(SceneRoot.name), root.visible]" }), "--confirm"];

function invoke(args: Step, stdin?: string) {
  const response = Bun.spawnSync([cli, ...args], { env, timeout: 20000,
    stdin: stdin === undefined ? "ignore" : Buffer.from(stdin), stdout: "pipe", stderr: "pipe" });
  const text = response.stdout.toString();
  assert(text.trim(), `${args[0]} exited ${response.exitCode}: ${response.stderr}`);
  const envelope = JSON.parse(text);
  assert.equal(envelope.ok, response.exitCode === 0, text);
  return { code: response.exitCode, envelope };
}

function payload(envelope: any) {
  assert.equal(envelope.ok, true, json(envelope.error));
  assert.equal(envelope.data.ok, true, json(envelope.data));
  return envelope.data;
}

function single(step: Step) {
  const body = payload(invoke([...step, ...globals]).envelope);
  assert(Object.hasOwn(body, "value"), json(body));
  return body.value;
}

function sendBatch(steps: Step[]) {
  return invoke(["--batch", ...globals], steps.map(json).join("\n") + "\n");
}

function batch(steps: Step[]) {
  const { results } = payload(sendBatch(steps).envelope);
  assert.equal(results.length, steps.length);
  return results.map((step: any) => {
    assert.equal(step.ok, true, json(step));
    assert(Object.hasOwn(step, "value"), json(step));
    return step.value;
  });
}

async function editor(label: string, test: (names: string[]) => void) {
  env.GDA_HOME = join(run, label);
  mkdirSync(env.GDA_HOME);
  const proc = Bun.spawn([godot, "--headless", "--language", "en", "--editor", "--path", project,
    "--log-file", join(run, label + ".log"), "res://Main.tscn"],
    { env, stdout: Bun.file(join(run, label + ".out")), stderr: Bun.file(join(run, label + ".err")) });
  try {
    const deadline = performance.now() + 60000;
    while (true) {
      assert.equal(proc.exitCode, null, `editor exited during ${label}`);
      const { envelope } = invoke([...tree, ...globals]);
      if (envelope.ok) {
        const state = payload(envelope).value;
        assert.equal(state.truncated, false);
        test(state.nodes.map((node: { name: string }) => node.name));
        return;
      }
      assert(performance.now() < deadline, json(envelope.error));
      await Bun.sleep(200);
    }
  } finally {
    if (proc.exitCode === null) proc.kill();
    await proc.exited;
  }
}

function benchmark() {
  const steps = Array.from({ length: 12 }, () => [get("Actor", "name"), get("Peer", "visible")]).flat();
  const expected = steps.map((_, index) => index % 2 === 0 ? "Actor" : false);
  const sequential = () => steps.map(single);
  const combined = () => batch(steps);
  assert.deepEqual(batch(steps.slice(0, 2)), expected.slice(0, 2));
  assert.deepEqual(steps.slice(0, 2).map(single), expected.slice(0, 2));
  function measure(execute: () => unknown[]) {
    const start = performance.now();
    const values = execute();
    const elapsed = performance.now() - start;
    assert.deepEqual(values, expected);
    return elapsed;
  }
  const singlesMs = measure(sequential);
  const batchMs = measure(combined);
  const reverseBatchMs = measure(combined);
  const reverseSinglesMs = measure(sequential);
  const operations = steps.length * 2;
  const sequentialMs = singlesMs + reverseSinglesMs;
  const combinedMs = batchMs + reverseBatchMs;
  const report = { operationsPerMode: operations, sequentialMs, combinedMs,
    sequentialOpsPerSecond: operations * 1000 / sequentialMs, batchOpsPerSecond: operations * 1000 / combinedMs,
    speedup: sequentialMs / combinedMs };
  writeFileSync(join(run, "throughput.json"), json(report));
  console.log("end-to-end CLI throughput", report);
}

const manifest = invoke(["commands", "--format", "json"]).envelope.data;
assert.equal(manifest.surface, "composed");
assert(manifest.capabilities.create.ref_dimensions.includes("class"));
assert(invoke(["help"]).envelope.data.commands.includes("exec"));
assert.equal(invoke(["help", "create"]).envelope.data.verb, "create");
assert.equal(invoke(["help", "exec", "--args"]).envelope.data.flag, "--args");
assert.equal(invoke(["help", "--batch"]).envelope.data.flag, "--batch");

const names = ["Main", "Actor", "Peer"];
const text = "原生计划\nsecond line\n";
const file = ["file", "--resource", "res://note.txt", "--confirm"];
const create = (name: string) => ["create", "--class", "Node2D", "--args", json({ name }), "--confirm"];
const group = (name: string) => ["call", "--scene", name, "--method", "add_to_group",
  "--args", json(["actors", true]), "--confirm"];

await editor("initial", baseline => {
  assert.deepEqual(baseline, ["Main"]);
  if (managed) {
    const health = ["get", "--managed", ".", "--property", "Health", "--confirm"];
    const values = batch([health, ["set", "--managed", ".", "--property", "Health", "--value", "41", "--confirm"],
      ["call", "--managed", ".", "--method", "Heal", "--args", "[1]", "--confirm"], health]);
    assert.deepEqual(values, [20, true, 42, 42]);
  }
  const session = single(["exec", "--runtime", "0", "--args", json({ op: "session" }), "--confirm"]);
  assert.equal(session.pending, false);
  const pending = invoke([...get(".", "name"), ...globals, "--wait", "0"]).envelope.data;
  assert.ok(pending.task_id);
  const fetched = invoke(["task", "get", pending.task_id, ...globals]).envelope;
  assert.equal(payload(fetched).value, "Main");
  const [prop, method] = batch([
    ["list", "--class", "Node2D", "--property", "visible"],
    ["list", "--scene", ".", "--method", "add_to_group"],
  ]);
  assert.equal(prop.type_name, "bool");
  assert.equal(method.args[0].type_name, "StringName");
  const denied = sendBatch([create("Rejected"), set("Rejected", false).slice(0, -1)]);
  assert.equal(denied.code, 4);
  assert.equal(denied.envelope.error.request_sent, false);
  assert.match(denied.envelope.error.message, /step 2:.*confirmation/i);
  assert.equal(single(tree).nodes.length, 1);

  const [actor, changed, visible, peer, copied, readback] = batch([
    [...create("Actor"), "--as", "actor"],
    ["set", "--memory", "actor", "--property", "visible", "--value", "false", "--confirm"],
    [...get("Actor", "visible"), "--as", "state"],
    create("Peer"),
    ["set", "--scene", "Peer", "--property", "visible", "--value", json({ $ref: "state" }), "--confirm"],
    get("Peer", "visible"),
  ]);
  assert.deepEqual([actor.name, peer.name], names.slice(1));
  assert.deepEqual([changed, visible, copied, readback], [false, false, false, false]);
  assert.equal(single(["get", "--object-id", actor.object_id, "--property", "name"]), "Actor");
  batch([group("Actor"), group("Peer")]);
  assert.deepEqual(single(members).sort(), ["Actor", "Peer"]);
  assert.deepEqual(single(["set", "--group", "actors", "--property", "visible", "--value", "true", "--confirm"]), [true, true]);
  assert.deepEqual(batch([get("Actor", "visible"), get("Peer", "visible")]), [true, true]);

  const stopped = sendBatch([set("Actor", false), get("Actor", "unknown_field"), set("Peer", false)]);
  assert.equal(stopped.code, 1, json(stopped));
  assert.equal(stopped.envelope.error.request_sent, true);
  const partial = stopped.envelope.error;
  assert.match(partial.message, /step 2:.*unknown_field/);
  assert.deepEqual(partial.results.map((step: { ok: boolean }) => step.ok), [true, false]);
  assert.deepEqual(batch([get("Actor", "visible"), get("Peer", "visible")]), [false, true]);
  assert.equal(single(set("Peer", false)), false);
  assert.deepEqual(single(script), ["Actor", "Main", false]);
  assert.equal(single(["watch", "--scene", "Actor", "--confirm"]).object_id, actor.object_id);
  assert.equal(single(resource).class, "PackedScene");
  const written = single([...file, "--args", json({ action: "write", content: text })]);
  assert.equal(written.bytes, Buffer.byteLength(text));
  assert.equal(single(file).content, text);
  const saved = single(["save", "--scene", ".", "--confirm"]);
  assert.equal(saved.disk_persisted, true);
  assert.equal(saved.path, "res://Main.tscn");
  assert.match(readFileSync(main, "utf8"), /name="Actor"/);
});

await editor("reopened", baseline => {
  assert.deepEqual(baseline, names);
  assert.deepEqual(single(members).sort(), ["Actor", "Peer"]);
  assert.deepEqual(batch([get("Actor", "visible"), get("Peer", "visible")]), [false, false]);
  assert.equal(single(file).content, text);
  assert.deepEqual(single(script), ["Actor", "Main", false]);
  benchmark();
});
console.log("native scene composition passed");