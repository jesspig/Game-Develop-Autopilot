import assert from "node:assert/strict";
import { copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, writeFileSync } from "node:fs";
import { join, relative, resolve } from "node:path";
import { generateGdextension, GDEXTENSION_NAME } from "../../devtools/lib/gdextension";

const [godot, buildDir = "build/debug"] = process.argv.slice(2);
assert(godot, "bun tests/e2e/runtime_input.ts <godot> [build/debug]");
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
const run = mkdtempSync(join(evidence, "runtime-input-"));
console.log("fixture", relative(process.cwd(), run));
const project = join(run, "fixture");
const addon = join(project, "addons/game-develop-autopilot");
const env: Record<string, string> = { ...process.env as Record<string, string>, GDA_FORCE_HEADLESS: "1",
  GDA_HOME: join(run, "home"), APPDATA: join(run, "app"), LOCALAPPDATA: join(run, "local"),
  XDG_DATA_HOME: join(run, "data"), XDG_CONFIG_HOME: join(run, "config"), XDG_CACHE_HOME: join(run, "cache") };
for (const dir of [project, env.GDA_HOME, env.APPDATA, env.LOCALAPPDATA, env.XDG_DATA_HOME, env.XDG_CONFIG_HOME, env.XDG_CACHE_HOME]) {
  mkdirSync(dir, { recursive: true });
}
writeFileSync(join(project, "project.godot"), [
  "config_version=5", "[application]", 'config/name="RuntimeInputPauseRegression"', 'run/main_scene="res://Main.tscn"',
  'config/features=PackedStringArray("4.8")',
  "[editor_plugins]", 'enabled=PackedStringArray("res://addons/game-develop-autopilot/game-develop-autopilot.gdextension")',
  "[rendering]", 'renderer/rendering_method="gl_compatibility"', "",
].join("\n"));
writeFileSync(join(project, "Main.gd"), [
  "extends Node2D",
  "",
  "var move_frames: int = 0",
  "var mouse_pressed: int = 0",
  "var mouse_released: int = 0",
  "",
  "func _ready() -> void:",
  "\tprocess_mode = Node.PROCESS_MODE_ALWAYS",
  "",
  "func _input(event: InputEvent) -> void:",
  "\tif event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_LEFT:",
  "\t\tif event.pressed:",
  "\t\t\tmouse_pressed += 1",
  "\t\telse:",
  "\t\t\tmouse_released += 1",
  "",
  "func _physics_process(_delta: float) -> void:",
  "\tif get_tree().paused:",
  "\t\treturn",
  "\tif Input.is_key_pressed(KEY_D):",
  "\t\tmove_frames += 1",
  "",
].join("\n"));
writeFileSync(join(project, "Main.tscn"), [
  '[gd_scene format=3]', '[ext_resource type="Script" path="res://Main.gd" id="1"]',
  '[node name="Main" type="Node2D"]', 'script = ExtResource("1")', "",
].join("\n"));
generateGdextension(addon);
copyFileSync(join(build, library), join(addon, library));
const imported = Bun.spawnSync([godot, "--headless", "--import", "--path", project,
  "--log-file", join(run, "import.log")], { env, timeout: 60000 });
assert.equal(imported.exitCode, 0, imported.stderr.toString());
writeFileSync(join(project, ".godot/extension_list.cfg"), `res://addons/game-develop-autopilot/${GDEXTENSION_NAME}\n`);

const globals = ["--project", project, "--backend", "godot"];
const tree = ["tree", "--scene", "."];
const json = (value: unknown) => JSON.stringify(value);

function call(args: string[]) {
  const response = Bun.spawnSync([cli, ...args], { env, timeout: 30000, stdin: "ignore", stdout: "pipe", stderr: "pipe" });
  const text = response.stdout.toString();
  let envelope: any = null;
  try { envelope = JSON.parse(text); } catch {}
  return { code: response.exitCode, text, envelope, stderr: response.stderr.toString() };
}

function parseRequestId(text: string): string {
  const match = text.match(/"request_id":(\d+)/);
  assert.ok(match, `missing numeric request_id: ${text.slice(0, 500)}`);
  return match[1];
}

async function pollRuntime(requestId: string) {
  const deadline = performance.now() + 15000;
  while (performance.now() < deadline) {
    const response = call(["get", "--runtime", requestId, ...globals, "--wait", "15"]);
    assert.equal(response.envelope?.ok, true, response.text || response.stderr);
    const value = response.envelope.data.value;
    if (value.pending === false) return value.result;
    await Bun.sleep(40);
  }
  throw new Error(`runtime request ${requestId} timed out`);
}

async function runtime(params: Record<string, unknown>, timeoutMs = 15000) {
  const deadline = performance.now() + timeoutMs;
  let last = "";
  while (performance.now() < deadline) {
    const response = call(["exec", "--runtime", "0", "--args", json(params), "--confirm", ...globals]);
    last = response.text || response.stderr;
    if (response.envelope?.ok === true && response.envelope.data?.ok === true) {
      const value = response.envelope.data.value;
      if (value?.pending === true) return pollRuntime(parseRequestId(response.text));
      return value?.result ?? value;
    }
    await Bun.sleep(150);
  }
  throw new Error(`runtime ${params.op} never became available: ${last.slice(0, 800)}`);
}

const snapshotCode = [
  'var game = get_tree().current_scene',
  'return {"paused": get_tree().paused, "d_down": Input.is_key_pressed(KEY_D), ',
  '  "left_mouse": Input.is_mouse_button_pressed(MOUSE_BUTTON_LEFT), ',
  '  "move_frames": game.move_frames, "mouse_pressed": game.mouse_pressed, ',
  '  "mouse_released": game.mouse_released}',
].join("\n");
const snapshot = () => runtime({ op: "eval", action: "script", source_code: snapshotCode });

async function waitSession(timeoutMs = 30000) {
  const deadline = performance.now() + timeoutMs;
  while (performance.now() < deadline) {
    const response = call(["exec", "--runtime", "0", "--args", json({ op: "session" }), "--confirm", ...globals]);
    const info = response.envelope?.data?.value?.result;
    if (typeof info === "string" && info.includes("Active: true") && info.includes("Running: true")) return;
    await Bun.sleep(200);
  }
  throw new Error("game session never became active");
}

async function main() {
  env.GDA_HOME = join(run, "editor-home");
  mkdirSync(env.GDA_HOME);
  const proc = Bun.spawn([godot, "--headless", "--language", "en", "--editor", "--path", project,
    "--log-file", join(run, "editor.log"), "res://Main.tscn"],
    { env, stdout: Bun.file(join(run, "editor.out")), stderr: Bun.file(join(run, "editor.err")) });
  try {
    const deadline = performance.now() + 60000;
    while (true) {
      assert.equal(proc.exitCode, null, `editor exited early; see ${join(run, "editor.log")}`);
      const response = call([...tree, ...globals]);
      if (response.envelope?.ok === true) break;
      assert.ok(performance.now() < deadline, `editor never became ready: ${response.text || response.stderr}`);
      await Bun.sleep(250);
    }
    const played = call(["exec", "--scene", ".", "--args", json({ code:
      'var editor = Engine.get_singleton("EditorInterface")\nif editor == null: return "no editor"\neditor.play_main_scene()\nreturn "play requested"' }),
      "--confirm", ...globals]);
    assert.equal(played.envelope?.ok, true, played.text || played.stderr);
    await waitSession();
    // Let the game bridge finish its ready handshake before the first queued runtime request.
    await Bun.sleep(2000);

    let baseline = await snapshot();
    assert.deepEqual({ paused: baseline.paused, d_down: baseline.d_down, left_mouse: baseline.left_mouse, move_frames: baseline.move_frames },
      { paused: false, d_down: false, left_mouse: false, move_frames: 0 });

    await runtime({ op: "scene_tree", action: "set_pause", paused: true });
    assert.equal((await snapshot()).paused, true);

    const started = performance.now();
    await runtime({ op: "input", type: "key", keycode: "D", pressed: true, duration_ms: 1000 });
    await Bun.sleep(100);
    const during = await snapshot();
    assert.equal(during.d_down, true, "timed key should be held while paused");
    assert.equal(during.move_frames, 0, "paused game must not advance movement");
    const remaining = 1150 - (performance.now() - started);
    if (remaining > 0) await Bun.sleep(remaining);
    const released = await snapshot();
    assert.equal(released.paused, true);
    assert.equal(released.d_down, false, "timed key must release on schedule while paused");
    assert.equal(released.move_frames, 0);

    await runtime({ op: "scene_tree", action: "set_pause", paused: false });
    await Bun.sleep(200);
    const resumed = await snapshot();
    assert.equal(resumed.paused, false);
    assert.equal(resumed.d_down, false);
    assert.equal(resumed.move_frames, 0, "resuming must not replay a released key");

    await runtime({ op: "scene_tree", action: "set_pause", paused: true });
    const pending = await runtime({ op: "input", sequence: [{ type: "key", keycode: "D", pressed: true, duration_ms: 500 }] });
    assert.equal(pending.sequence, "scheduled");
    await Bun.sleep(650);
    const afterSequence = await snapshot();
    assert.equal(afterSequence.paused, true);
    assert.equal(afterSequence.d_down, false, "input.sequence timed step must release while paused");
    await runtime({ op: "scene_tree", action: "set_pause", paused: false });
    await Bun.sleep(150);
    assert.equal((await snapshot()).move_frames, 0, "input.sequence release must survive resume");

    await runtime({ op: "scene_tree", action: "set_pause", paused: true });
    const frameSequence = await runtime({ op: "input_sequence", timeout_ms: 4000,
      inputs: [{ kind: "key", keycode: "D", pressed: true, duration_ms: 500, at_frame: 1 }] });
    assert.equal(frameSequence.completed, true);
    await Bun.sleep(650);
    const afterFrameSequence = await snapshot();
    assert.equal(afterFrameSequence.paused, true);
    assert.equal(afterFrameSequence.d_down, false, "input_sequence timed item must release while paused");
    await runtime({ op: "scene_tree", action: "set_pause", paused: false });
    await Bun.sleep(150);
    assert.equal((await snapshot()).move_frames, 0, "input_sequence release must survive resume");

    await runtime({ op: "scene_tree", action: "set_pause", paused: true });
    await runtime({ op: "input", type: "mouse_button", button_index: 1, position: { x: 120, y: 100 }, click: true });
    await Bun.sleep(180);
    const afterClick = await snapshot();
    assert.equal(afterClick.paused, true);
    assert.equal(afterClick.left_mouse, false, "mouse click must release while paused");
    assert.equal(afterClick.mouse_pressed, 1);
    assert.equal(afterClick.mouse_released, 1, "click release event must arrive while paused");
    await runtime({ op: "scene_tree", action: "set_pause", paused: false });

    await runtime({ op: "input", type: "key", keycode: "D", pressed: true, duration_ms: 300 });
    await Bun.sleep(450);
    const normal = await snapshot();
    assert.equal(normal.paused, false);
    assert.equal(normal.d_down, false);
    assert.ok(normal.move_frames > 5, "unpaused timed key must still move the game");
    writeFileSync(join(run, "result.json"), json({ baseline, during, released, resumed, afterSequence, afterFrameSequence, afterClick, normal }));
    console.log("runtime pause input passed", { move_frames: normal.move_frames });
  } finally {
    try {
      call(["exec", "--scene", ".", "--args", json({ code:
        'var editor = Engine.get_singleton("EditorInterface")\nif editor != null: editor.stop_playing_scene()\nreturn "stop requested"' }),
        "--confirm", ...globals]);
    } catch {}
    if (proc.exitCode === null) proc.kill();
    await proc.exited;
  }
}

await main();
